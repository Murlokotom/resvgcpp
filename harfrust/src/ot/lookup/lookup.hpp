// Port of harfrust-0.16.1/src/ot/lookup/mod.rs: the lookup and subtable
// containers.
//
// A lookup is a list of subtables plus a digest of the glyphs they can touch.
// `apply_forward` scans the buffer for a glyph the digest may contain, then asks
// the lookup to apply; the first subtable whose coverage contains the glyph
// wins. The port keeps that shape so the pass loops read like upstream.
//
// Only the subtable kinds the port has ported so far are here. `CachedSubtable`
// dispatches on a `kind` tag, and unknown kinds simply never match, which is
// what an absent table does upstream once it has been filtered out.

#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <span>
#include <vector>

#include "budget.hpp"
#include "ot/apply.hpp"
#include "ot/gpos/mod.hpp"
#include "ot/layout.hpp"
#include "ot/lookup/coverage.hpp"
#include "set_digest.hpp"

namespace harfrust::ot {

/// Port of `CachedSubtableKind`: which subtable format this is.
///
/// C++ deviation: upstream is a tagged enum holding each format's parsed data.
/// The port keeps the payloads in their own structures and names the kind, so a
/// subtable is a plain struct with a switch in `apply`.
enum class SubtableKind : uint8_t {
    /// GSUB lookup type 1, format 1: coverage glyphs map to glyph + delta.
    SingleSubst1,
    /// GSUB lookup type 1, format 2: coverage glyphs map through a list.
    SingleSubst2,
    /// GSUB lookup type 2: one glyph becomes a sequence.
    MultipleSubst,
    /// GSUB lookup type 4: a sequence becomes one glyph.
    LigatureSubst,
    /// GSUB lookup type 3: choose one alternate by the feature value.
    AlternateSubst,
    /// GSUB lookup type 8: a chaining substitution applied backwards.
    ReverseChainSubst,
    /// GPOS lookup type 1, format 1: one value record for every covered glyph.
    SinglePos1,
    /// GPOS lookup type 1, format 2: a value record per covered glyph.
    SinglePos2,
    /// GPOS lookup type 2, format 1: explicit pair sets.
    PairPos1,
    /// GPOS lookup type 2, format 2: pair values by glyph class.
    PairPos2,
    /// GPOS lookup type 3: cursive attachment.
    CursivePos,
    /// GPOS lookup type 4: mark-to-base attachment.
    MarkBasePos,
    /// GPOS lookup type 5: mark-to-ligature attachment.
    MarkLigPos,
    /// GPOS lookup type 6: mark-to-mark attachment.
    MarkMarkPos,
    /// Context/chained-context by glyph or class sequences (formats 1, 2, 4, 5
    /// of both tables).
    ChainContextRules,
    /// Context/chained-context by coverage (formats 3 and 6 of both tables).
    ChainContextCoverage,
};

/// Port of `gsub::SingleSubst1` (the format-1 mapping, applied as `+delta`).
struct SingleSubst1 {
    int32_t delta = 0;

    /// Port of the format-1 apply: `glyph + delta`, wrapped to 16 bits.
    [[nodiscard]] uint32_t apply(uint32_t glyph) const {
        return (glyph + uint32_t(delta)) & 0xFFFF;
    }
};

/// Port of `gsub::SingleSubst2` (an explicit substitution table).
struct SingleSubst2 {
    /// The substitute glyph for coverage index `i`.
    std::vector<uint16_t> substitutes;

    /// Port of the format-2 apply.
    [[nodiscard]] std::optional<uint32_t> apply(uint32_t index) const {
        if (index >= substitutes.size()) return std::nullopt;
        return substitutes[index];
    }
};

/// Port of `gsub::MultipleSubst1`: one glyph becoming a sequence.
///
/// Rust keeps the sequence offsets and reads each sequence on demand; the port
/// resolves them once, because a lookup is rebuilt per application anyway and
/// the sequences are small.
struct MultipleSubst {
    /// `sequences[coverage index]` replaces the covered glyph.
    std::vector<std::vector<uint16_t>> sequences;
};

/// Port of `gsub::LigatureSet` / `gsub::Ligature`: one first component, then
/// the alternative ligatures that start with it.
struct Ligature {
    /// The glyph that replaces the whole sequence.
    uint16_t glyph = 0;
    /// The components *after* the first one (`component_glyph_ids`).
    std::vector<uint16_t> components;
};

/// Port of `gsub::LigatureSubst1`: `sets[coverage index]` holds the ligatures
/// that start at the covered glyph.
struct LigatureSubst {
    std::vector<std::vector<Ligature>> sets;
};

/// Port of `gsub::AlternateSubst1`: `sets[coverage index]` lists the
/// alternatives for the covered glyph.
struct AlternateSubst {
    std::vector<std::vector<uint16_t>> sets;
};

/// Port of `gsub::ReverseChainSubst1`: substitutes plus the backtrack and
/// lookahead contexts, each a list of coverages.
struct ReverseChainSubst {
    /// The substitute for coverage index `i`.
    std::vector<uint16_t> substitutes;
    /// The backtrack coverages, nearest first.
    std::vector<Coverage> backtrack;
    /// The lookahead coverages, nearest first.
    std::vector<Coverage> lookahead;
};

/// Port of `gpos::ValueFormat`: which fields a value record carries, in the
/// order they appear.
namespace value_format {
inline constexpr uint16_t X_PLACEMENT = 0x0001;
inline constexpr uint16_t Y_PLACEMENT = 0x0002;
inline constexpr uint16_t X_ADVANCE = 0x0004;
inline constexpr uint16_t Y_ADVANCE = 0x0008;
inline constexpr uint16_t X_PLACEMENT_DEVICE = 0x0010;
inline constexpr uint16_t Y_PLACEMENT_DEVICE = 0x0020;
inline constexpr uint16_t X_ADVANCE_DEVICE = 0x0040;
inline constexpr uint16_t Y_ADVANCE_DEVICE = 0x0080;
inline constexpr uint16_t ANY_DEVICE_OR_VARIDX =
    X_PLACEMENT_DEVICE | Y_PLACEMENT_DEVICE | X_ADVANCE_DEVICE | Y_ADVANCE_DEVICE;
} // namespace value_format

/// Port of `ValueRecord`: a record's position and its format, read on demand.
///
/// `data` is the offset data of the table *containing* the record, because the
/// device/variation offsets inside a record are relative to that table.
struct ValueRecord {
    std::span<const uint8_t> data;
    size_t offset = 0;
    uint16_t format = 0;

    /// Port of `record_byte_len`: two bytes per set bit.
    [[nodiscard]] size_t byte_len() const {
        return size_t(std::popcount(uint16_t(format & 0x00FF))) * 2;
    }
};

/// Port of `SinglePos1` / `SinglePos2` payloads.
struct SinglePos1 {
    ValueRecord value;
};
struct SinglePos2 {
    /// The first value record; record `i` starts `byte_len` past the previous.
    ValueRecord values;
    uint32_t count = 0;
};

/// One explicit pair: the second glyph and the two value records.
struct PairValue {
    uint16_t second = 0;
    ValueRecord value1;
    ValueRecord value2;
};

/// Port of `PairPos1`: `pair_sets[coverage index]` lists the pairs that start
/// with the covered glyph, sorted by second glyph.
struct PairPos1 {
    std::vector<std::vector<PairValue>> pair_sets;
};

/// Port of `PairPos2`: pair values by first/second class.
struct PairPos2 {
    ClassDef class_def1;
    ClassDef class_def2;
    /// `class1_count` rows of `class2_count` records. Empty when the matrix is
    /// truncated.
    uint16_t class1_count = 0;
    uint16_t class2_count = 0;
    /// The matrix, or empty when unreadable.
    std::vector<uint8_t> matrix;
    /// Where the matrix starts within the subtable's data.
    size_t matrix_offset = 0;
    uint16_t format1 = 0;
    uint16_t format2 = 0;
};

/// Port of `AnchorTable` as `resolve_anchor` consumes it: the design-unit
/// coordinates. Device deltas are resolved only for variable fonts, which this
/// port does not shape, so the coordinates are the whole anchor here.
struct Anchor {
    float x = 0;
    float y = 0;
};

/// Port of `CursivePos1`: `anchors[2 * coverage index]` is the entry anchor and
/// the next one the exit anchor.
struct CursivePos {
    /// Entry/exit anchors per covered glyph; empty entry or exit means the
    /// offset was zero.
    struct EntryExit {
        std::optional<Anchor> entry;
        std::optional<Anchor> exit;
    };
    std::vector<EntryExit> anchors;
};

/// Port of `gpos::Marks`: a mark array, one (class, anchor offset) record per
/// mark. The anchor offsets are relative to the array's start.
struct Marks {
    std::span<const uint8_t> data;
    uint32_t count = 0;
};

/// Port of `AnchorRows`: rows of anchor offsets, one column per mark class.
struct AnchorRows {
    std::span<const uint8_t> data;
    /// Where the offsets start (after the row count).
    size_t offsets_at = 0;
    uint32_t rows = 0;
    uint16_t columns = 0;
};

/// Port of `MarkBasePos1`. The subtable's own `coverage` is the *mark*
/// coverage; the base coverage is separate.
struct MarkBasePos {
    Coverage base_coverage;
    Marks marks;
    AnchorRows bases;
};

/// Port of `MarkLigPos1`. `coverage` is the mark coverage here too.
struct MarkLigPos {
    Coverage ligature_coverage;
    Marks marks;
    /// The ligature array's bytes, and where its per-ligature offsets start.
    std::span<const uint8_t> ligature_data;
    size_t ligature_offsets_at = 0;
    uint16_t mark_class_count = 0;
};

/// Port of `MarkMarkPos1`. `coverage` is mark1 (the attaching mark).
struct MarkMarkPos {
    Coverage mark2_coverage;
    Marks marks1;
    AnchorRows marks2;
};

/// One parsed context rule: the three value sequences and its lookup records.
///
/// Port of `ParsedRule`. `backtrack`, `input` and `lookahead` hold rule values
/// (glyph ids or classes depending on the subtable); `input` excludes the first
/// glyph, which the coverage already matched.
struct ParsedRule {
    std::vector<uint32_t> backtrack;
    std::vector<uint32_t> input;
    std::vector<uint32_t> lookahead;
    std::vector<SequenceLookupRecord> records;
    bool chained = false;
};

/// A rule set: the rules that start at one covered glyph or class.
struct RuleSet {
    std::vector<ParsedRule> rules;
};

/// Port of `RuleLayout`.
struct RuleLayout {
    bool chained = false;
    uint8_t offset_width = 2;
};

/// Port of `ChainContext1` / `ChainContext2`: the rule-based formats.
struct ChainContextRules {
    /// One rule set per covered glyph (or class for the class-based formats).
    std::vector<RuleSet> rule_sets;
    RuleLayout layout;
    /// For the class-based formats: the three class definitions. None for the
    /// glyph-based ones.
    bool uses_classes = false;
    ClassDef backtrack_class;
    ClassDef input_class;
    ClassDef lookahead_class;
};

/// Port of `ChainContext3`: the coverage-based formats.
///
/// `coverage` is the first input coverage (the one the lookup's `index` came
/// from); `inputs` holds the rest.
struct ChainContextCoverage {
    std::vector<Coverage> inputs;
    std::vector<Coverage> backtrack;
    std::vector<Coverage> lookahead;
    std::vector<SequenceLookupRecord> records;
    bool chained = false;
};

/// Port of `SecondGlyph`: the result of finding the glyph after the current
/// one, cached so a lookup's subtables share one search.
struct SecondGlyph {
    enum class State { Unknown, Missing, Found, Failed };
    State state = State::Unknown;
    size_t unsafe_to = 0;
    size_t index = 0;
    size_t buf_idx = 0;
    uint32_t glyph = 0;
};

/// Port of `CachedSubtableKind`'s variants: exactly the payload types, in the
/// order `SubtableKind` lists them.
using SubtablePayload =
    std::variant<SingleSubst1, SingleSubst2, MultipleSubst, LigatureSubst, AlternateSubst,
                 ReverseChainSubst, SinglePos1, SinglePos2, PairPos1, PairPos2, CursivePos,
                 MarkBasePos, MarkLigPos, MarkMarkPos, ChainContextRules, ChainContextCoverage>;

/// Port of `CachedSubtable`.
///
/// C++ deviation: upstream is `enum CachedSubtableKind { Single(SingleSubst1),
/// ... }`, so only one payload exists at a time. The port had every payload as a
/// member, which cost 1656 bytes per subtable (`sizeof` measured) and 103 MiB for
/// one 65535-subtable lookup. `std::variant` restores upstream's shape: one
/// payload, and `payload<T>()` replaces the old `sub.field` spelling.
class CachedSubtable {
public:
    SubtableKind kind = SubtableKind::SingleSubst1;
    /// The glyphs the subtable may apply to.
    SetDigest digest;
    /// The coverage of the glyph that a match starts at.
    Coverage coverage;

    /// The one payload this subtable carries, selected by `kind`.
    SubtablePayload payload;

    /// The payload as `T`. The caller must have checked `kind` first, which is
    /// exactly the invariant upstream's `match` encodes.
    template <typename T>
    [[nodiscard]] const T& payload_as() const {
        return std::get<T>(payload);
    }
    template <typename T>
    [[nodiscard]] T& payload_as() {
        return std::get<T>(payload);
    }

    /// Sets the payload and its `kind` together, so they cannot disagree.
    template <typename T>
    void set_payload(SubtableKind k) {
        kind = k;
        payload.emplace<T>();
    }

    /// Port of `coverage_index`.
    [[nodiscard]] std::optional<uint32_t> coverage_index(uint32_t glyph) const {
        return coverage.get(glyph);
    }

    /// Port of `CachedSubtableKind::apply`: apply at `index` (the coverage
    /// index). Returns whether the subtable applied.
    bool apply(ApplyContext& ctx, uint32_t index) const;

    /// Port of `gsub::MultipleSubst1::apply`.
    bool apply_multiple_subst(ApplyContext& ctx, uint32_t index) const;
    /// Port of `apply_ligature_set` / `apply_ligature`.
    bool apply_ligature_subst(ApplyContext& ctx, uint32_t index) const;
    bool apply_one_ligature(ApplyContext& ctx, const Ligature& lig) const;
    /// Port of `apply_alternate_set`.
    bool apply_alternate_subst(ApplyContext& ctx, uint32_t index) const;
    /// Port of `ReverseChainSubst1::apply`.
    bool apply_reverse_chain_subst(ApplyContext& ctx, uint32_t index) const;
    /// Port of `gpos::SinglePos1::apply` / `SinglePos2::apply`.
    bool apply_single_pos1(ApplyContext& ctx) const;
    bool apply_single_pos2(ApplyContext& ctx, uint32_t index) const;
    /// Port of `PairPos1::apply` / `PairPos2::apply`, sharing `second`.
    bool apply_pair_pos1(ApplyContext& ctx, uint32_t index, SecondGlyph& second) const;
    bool apply_pair_pos2(ApplyContext& ctx, SecondGlyph& second) const;
    /// Port of `CursivePos1::apply`.
    bool apply_cursive_pos(ApplyContext& ctx, uint32_t index) const;
    /// Port of `MarkBasePos1::apply` / `MarkLigPos1::apply` /
    /// `MarkMarkPos1::apply`.
    bool apply_mark_base_pos(ApplyContext& ctx, uint32_t index) const;
    bool apply_mark_lig_pos(ApplyContext& ctx, uint32_t index) const;
    bool apply_mark_mark_pos(ApplyContext& ctx, uint32_t index) const;
    /// Port of `ChainContext1::apply` / `ChainContext2::apply`.
    bool apply_chain_rules(ApplyContext& ctx, uint32_t index) const;
    /// Port of `ChainContext3::apply`.
    bool apply_chain_coverage(ApplyContext& ctx, uint32_t index) const;
};

/// Port of `CachedLookup`.
class CachedLookup {
public:
    /// Port of `props`: the lookup flags, with the mark filtering set in the
    /// high word.
    uint32_t props = 0;
    bool is_subst = false;
    bool is_reversed = false;
    SetDigest digest;
    SetDigest digest_second;
    std::vector<CachedSubtable> subtables;

    /// Port of `props()`.
    [[nodiscard]] uint32_t props_bits() const { return props; }
    /// Port of `is_reverse()`.
    [[nodiscard]] bool is_reverse() const { return is_reversed; }

    /// Port of `apply`: try the subtables in turn, returning whether one
    /// applied. `use_hot_subtable_cache` is accepted for signature parity; the
    /// port has no glyph-info class cache yet, so it is unused.
    ///
    /// `second` lets a lookup share the search for the pair's second glyph
    /// between its subtables, as upstream's `walk_sharing_second_glyph` does.
    std::optional<bool> apply(ApplyContext& ctx, bool use_hot_subtable_cache) const;
    std::optional<bool> apply_with_second(ApplyContext& ctx, SecondGlyph& second) const;
};

// ---- internal API shared between the port's lookup files -------------------
//
// Upstream these live in one crate module, so the Rust compiler lets `mod.rs`,
// `build.rs`, `gsub.rs`, `gpos.rs` and `context.rs` call each other freely. The
// C++ port keeps them in separate translation units to mirror the file layout,
// so the few cross-file helpers are declared here.

/// Port of `resolve_anchor`: an anchor's design-unit coordinates. Used by the
/// cursive and mark readers (`build.rs`) and by their appliers (`gpos.rs`).
[[nodiscard]] std::optional<Anchor> resolve_anchor(std::span<const uint8_t> data, size_t at);

/// Port of `AnchorRows::read`.
[[nodiscard]] AnchorRows anchor_rows_read(std::span<const uint8_t> data, size_t count_width,
                                          uint16_t columns, size_t width);

/// Port of `AnchorRows::get`.
[[nodiscard]] std::optional<Anchor> anchor_rows_get(const AnchorRows& rows, size_t row,
                                                    size_t column);

/// Port of `Marks::get`.
[[nodiscard]] std::optional<std::pair<Anchor, size_t>> marks_get(const Marks& marks,
                                                                 size_t index);

/// Port of `Rules::read` for a whole rule-set array.
void read_rule_sets(std::span<const uint8_t> data, size_t sets_count,
                    const RuleLayout& layout, size_t width, size_t sets_offsets_at,
                    std::vector<RuleSet>& out, Budget& budget);

/// Reads a count and that many coverage offsets.
[[nodiscard]] std::vector<Coverage> read_coverage_list(std::span<const uint8_t> data,
                                                       size_t count_at);

/// Port of `apply_value`: adds a value record to a glyph's position.
bool apply_value(ApplyContext& ctx, size_t idx, const ValueRecord& record);

/// Port of `attach_mark`: records a mark's attachment to a base.
bool attach_mark(ApplyContext& ctx, const Anchor& base_anchor, const Anchor& mark_anchor,
                 size_t base_pos);

/// Port of `cross_offset`: the cross-direction offset along an attachment chain.
[[nodiscard]] std::optional<int32_t> cross_offset(const Buffer& buffer, size_t start,
                                                  bool reversed);

/// Port of `apply_pair`: applies a pair's two value records.
bool apply_pair(ApplyContext& ctx, size_t second_index, size_t buf_idx,
                const ValueRecord& value1, const ValueRecord& value2);

/// Builds the cached form of lookup `index` from a parsed table.
///
/// Port of `cache_lookup` for the subtable kinds the port supports. A lookup
/// whose type is not ported yields a lookup with no subtables, so it can never
/// apply — the same effect as upstream skipping an unreadable subtable.
std::optional<CachedLookup> build_lookup(const LayoutTable& table, size_t index,
                                         bool is_subst, Budget& budget);

} // namespace harfrust::ot
