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

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ot/apply.hpp"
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

/// Port of `CachedSubtable`.
class CachedSubtable {
public:
    SubtableKind kind = SubtableKind::SingleSubst1;
    /// The glyphs the subtable may apply to.
    SetDigest digest;
    /// The coverage of the glyph that a match starts at.
    Coverage coverage;

    /// Format-1 payload.
    SingleSubst1 single1;
    /// Format-2 payload.
    SingleSubst2 single2;

    /// Port of `coverage_index`.
    [[nodiscard]] std::optional<uint32_t> coverage_index(uint32_t glyph) const {
        return coverage.get(glyph);
    }

    /// Port of `CachedSubtableKind::apply`: apply at `index` (the coverage
    /// index). Returns whether the subtable applied.
    bool apply(ApplyContext& ctx, uint32_t index) const;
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
    std::optional<bool> apply(ApplyContext& ctx, bool use_hot_subtable_cache) const;
};

/// Builds the cached form of lookup `index` from a parsed table.
///
/// Port of `cache_lookup` for the subtable kinds the port supports. A lookup
/// whose type is not ported yields a lookup with no subtables, so it can never
/// apply — the same effect as upstream skipping an unreadable subtable.
std::optional<CachedLookup> build_lookup(const LayoutTable& table, size_t index,
                                         bool is_subst);

} // namespace harfrust::ot
