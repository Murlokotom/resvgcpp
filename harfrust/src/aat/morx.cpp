// Port of harfrust-0.16.1/src/aat/morx.rs, the engine.
//
// Five subtable kinds share one driver: a state machine steps a glyph at a time,
// a per-kind context object reacts to each transition, and three of the five
// produce output in a separate output buffer (`in_place() == false`), which is
// why `drive` has to clear and sync around them.
//
// The kinds and their notable traps:
//
//  * **Rearrangement** rotates a run. The action is a two-nibble code that says
//    how many glyphs move from each end (and whether each moved group reverses),
//    which is not a general permutation - the rotate_left/rotate_right shape is
//    what makes `AxCD => CDxA` and `ABxCD => DCxBA` both fall out of one map.
//  * **Contextual** applies a mark substitution and then a current
//    substitution, each through a lookup the entry selects. CoreText skips both
//    for an end-of-text transition unless a mark was explicitly set.
//  * **Ligature** sums per-component indices through the components array to
//    pick the output ligature, then deletes the consumed glyphs from the *end*
//    of the match backwards and merges the clusters.
//  * **Non-contextual** is a per-glyph lookup with no machine.
//  * **Insertion** has two independent insertions per entry (at the mark and at
//    the current glyph) with their own "before/after" bits, and the `DontAdvance`
//    flag changes whether the cursor lands before or after the inserted glyphs.
//
// `drive`'s safe-to-break bookkeeping is shared with `kern`/`kerx` and its
// cluster-range filter is what makes per-feature ranges work: a subtable whose
// flags do not cover the current cluster is skipped *glyph by glyph*, not
// wholesale, because a chain can span several ranges.

#include "aat/morx.hpp"

#include <algorithm>
#include <array>
#include <type_traits>
#include <optional>
#include <vector>

#include "aat/common.hpp"
#include "tables/aat.hpp"
#include "aat/layout.hpp"
#include "buffer.hpp"
#include "ot/layout.hpp"
#include "saturating.hpp"
#include "scale.hpp"

namespace harfrust::aat {

namespace {

using read_fonts::tables::morx::ContextualEntryData;
using read_fonts::tables::morx::ContextualSubtable;
using read_fonts::tables::morx::InsertionEntryData;
using read_fonts::tables::morx::InsertionSubtable;
using read_fonts::tables::morx::LigatureSubtable;

using read_fonts::tables::morx::SubtableKind;
using read_fonts::tables::aat::ExtendedStateTable;
using read_fonts::tables::aat::StateEntry;

/// Port of the `ContextualActions` trait: how an entry's payload names a
/// substitution, for one table.
///
/// `morx` payloads are lookup indices (`0xFFFF` = none); `mort` payloads are
/// signed word offsets (`0` = none).
template <typename Kind>
struct MorphActions;

template <>
struct MorphActions<read_fonts::tables::morx::SubtableKind> {
    using Contextual = ContextualSubtable;
    using Ligature = LigatureSubtable;
    using Insertion = InsertionSubtable;

    static bool mark_action(uint16_t mark, uint16_t /*current*/) { return mark != 0xFFFF; }
    static bool current_action(uint16_t /*mark*/, uint16_t current) { return current != 0xFFFF; }

    static std::optional<uint16_t> mark_replacement(const Contextual& table, uint16_t mark,
                                                    uint16_t glyph) {
        const auto lookup = table.lookup(mark);
        return lookup.has_value() ? lookup->value_u16(glyph) : std::nullopt;
    }
    static std::optional<uint16_t> current_replacement(const Contextual& table, uint16_t current,
                                                       uint16_t glyph) {
        const auto lookup = table.lookup(current);
        return lookup.has_value() ? lookup->value_u16(glyph) : std::nullopt;
    }

    // Ligature: three arrays read to the end of the body.
    static std::optional<uint32_t> action(const Ligature& table, size_t index) {
        if (index >= table.ligature_actions.size()) return std::nullopt;
        return table.ligature_actions[index];
    }
    static size_t next_action(size_t index) { return index + 1; }
    static std::optional<uint16_t> component(const Ligature& table, uint32_t glyph, int32_t offset) {
        const int64_t index = int64_t(glyph) + int64_t(offset);
        if (index < 0 || size_t(index) >= table.components.size()) return std::nullopt;
        return table.components[size_t(index)];
    }
    static std::optional<uint16_t> ligature(const Ligature& table, uint32_t index) {
        if (index >= table.ligatures.size()) return std::nullopt;
        return table.ligatures[index];
    }

    static std::optional<uint32_t> action_start(const StateEntry& entry) {
        if ((entry.flags & 0x2000) == 0) return std::nullopt;
        return size_t(entry.payload_mark);
    }
};

template <>
struct MorphActions<read_fonts::tables::mort::SubtableKind> {
    using Contextual = read_fonts::tables::mort::ContextualSubtable;
    using Ligature = read_fonts::tables::mort::LigatureSubtable;
    using Insertion = read_fonts::tables::mort::InsertionSubtable;

    // `mort` payloads are signed offsets; `0` means "none".
    static bool mark_action(uint16_t mark, uint16_t /*current*/) { return int16_t(mark) != 0; }
    static bool current_action(uint16_t /*mark*/, uint16_t current) { return int16_t(current) != 0; }

    static std::optional<uint16_t> mark_replacement(const Contextual& table, uint16_t mark,
                                                    uint16_t glyph) {
        // Port of `mort::ContextualSubtable::mark_replacement`: a zero glyph id
        // means "no substitution", as upstream's `.filter(|g| *g != NOTDEF)`.
        const auto value = table.substitution(int16_t(mark), glyph);
        if (!value.has_value() || *value == 0) return std::nullopt;
        return value;
    }
    static std::optional<uint16_t> current_replacement(const Contextual& table, uint16_t current,
                                                       uint16_t glyph) {
        const auto value = table.substitution(int16_t(current), glyph);
        if (!value.has_value() || *value == 0) return std::nullopt;
        return value;
    }

    // Ligature: absolute offsets, and `next_action` advances by one *word*.
    static std::optional<uint32_t> action(const Ligature& table, size_t index) {
        return table.ligature_action(index);
    }
    static size_t next_action(size_t index) { return index + 4; }
    static std::optional<uint16_t> component(const Ligature& table, uint32_t glyph, int32_t offset) {
        const int64_t word = int64_t(glyph) + int64_t(offset);
        if (word < -int64_t(INT32_MAX) || word > int64_t(INT32_MAX)) return std::nullopt;
        return table.component(int32_t(word));
    }
    static std::optional<uint16_t> ligature(const Ligature& table, uint32_t index) {
        return table.ligature(index);
    }

    static std::optional<uint32_t> action_start(const StateEntry& entry) {
        // Port of `mort`: the low 14 bits are the action's byte offset.
        const uint16_t offset = entry.flags & 0x3FFF;
        if (offset == 0) return std::nullopt;
        return size_t(offset);
    }
};

/// Port of `LIGATURE_MAX_MATCHES`: the match stack is a fixed 64-entry ring.
constexpr size_t LIGATURE_MAX_MATCHES = 64;

/// Port of `get_morph_class`.
/// Port of `MorphStateTable`: the two state-table shapes behind one interface.
///
/// `morx` reads the extended table and `mort` the legacy one. The only difference
/// that matters to the engine is the class argument's width: the legacy `entry`
/// takes a `u8` (and clamps wider values to `OUT_OF_BOUNDS`), which is exactly
/// what upstream's `impl MorphStateTable for StateTable` does.
template <typename Machine>
class MorphMachine {
public:
    explicit MorphMachine(const Machine& machine) : machine_(machine) {}

    [[nodiscard]] size_t n_classes() const { return machine_.n_classes(); }

    [[nodiscard]] std::optional<uint16_t> class_of(uint32_t glyph) const {
        return machine_.class_of(glyph);
    }

    [[nodiscard]] std::optional<StateEntry> entry(int32_t state, uint16_t klass) const {
        if constexpr (std::is_same_v<Machine, read_fonts::tables::aat::StateTable>) {
            // Port of `u8::try_from(class).unwrap_or(OUT_OF_BOUNDS)`.
            const uint8_t legacy = klass > 0xFF ? uint8_t(1) : uint8_t(klass);
            return machine_.entry(state, legacy);
        } else {
            return machine_.entry(state, klass);
        }
    }

    /// Port of `CollectGlyphs` for the adjusted table: the glyphs in `filter`'s
    /// classes. `morx` walks a `Lookup`, `mort` its byte class array.
    void collect_glyphs(U32Set& glyphs, const std::function<bool(uint32_t)>& filter) const {
        if constexpr (std::is_same_v<Machine, read_fonts::tables::aat::StateTable>) {
            const uint32_t first = machine_.class_first_glyph();
            const uint32_t count = machine_.class_count();
            for (uint32_t i = 0; i < count; ++i) {
                const auto klass = machine_.class_at(i);
                if (!klass.has_value()) break;
                if (filter(uint32_t(*klass))) glyphs.insert(first + i);
            }
        } else {
            U32SetCollector sink(glyphs);
            machine_.class_table().collect_glyphs(sink, filter);
        }
    }

    /// Port of `MorphStateTable::build_safe_to_break`.
    [[nodiscard]] SafeToBreakSubtable build_safe_to_break(SafeToBreakAccel& accel,
                                                          const read_fonts::FontData& data,
                                                          EntryPredicate is_actionable,
                                                          EntryPredicate can_advance) const {
        if constexpr (std::is_same_v<Machine, read_fonts::tables::aat::StateTable>) {
            return build_legacy_safe_to_break(accel, machine_, is_actionable, can_advance);
        } else {
            return build_extended_safe_to_break(accel, machine_, data, is_actionable,
                                                can_advance);
        }
    }

private:
    const Machine& machine_;
};

template <typename Machine>
uint16_t morph_class(const MorphMachine<Machine>& machine, uint32_t glyph_id,
                     ClassCache& cache) {
    if (const auto klass = cache.get(glyph_id); klass.has_value()) return uint16_t(*klass);
    const auto found = machine.class_of(glyph_id);
    const uint16_t klass = found.value_or(1);  // class::OUT_OF_BOUNDS
    cache.set(glyph_id, klass);
    return klass;
}

/// Port of `range_for_cluster`: find the feature range holding `cluster`, given
/// the previous glyph's range. Monotone clusters stay put or move one step;
/// non-monotone ones are binary searched.
size_t range_for_cluster(const std::vector<RangeFlags>& ranges, size_t range, uint32_t cluster) {
    for (int i = 0; i < 4; ++i) {
        if (cluster < ranges[range].cluster_first) {
            if (range == 0) break;
            --range;
        } else if (cluster > ranges[range].cluster_last) {
            if (range + 1 >= ranges.size()) break;
            ++range;
        } else {
            return range;
        }
    }
    // `partition_point(|r| r.cluster_last < cluster)`.
    size_t lo = 0;
    size_t hi = ranges.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (ranges[mid].cluster_last < cluster) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return std::min(lo, ranges.empty() ? size_t(0) : ranges.size() - 1);
}

// ---------------------------------------------------------------------------
// Rearrangement
// ---------------------------------------------------------------------------

/// Port of `RearrangementCtx`.
struct RearrangementCtx {
    static constexpr uint16_t MARK_FIRST = 0x8000;
    static constexpr uint16_t DONT_ADVANCE = 0x4000;
    static constexpr uint16_t MARK_LAST = 0x2000;
    static constexpr uint16_t VERB = 0x000F;

    size_t start = 0;
    size_t end = 0;

    /// Port of `perform_action`.
    void perform_action(uint16_t flags, AatApplyContext& ac) const {
        // The map has one nibble per side: 0 no move, 1/2 move that many, 3
        // moves two *and reverses them*.
        static constexpr uint8_t MAP[16] = {
            0x00, 0x10, 0x01, 0x11, 0x20, 0x30, 0x02, 0x03, 0x12,
            0x13, 0x21, 0x31, 0x22, 0x32, 0x23, 0x33,
        };

        const uint8_t m = MAP[flags & VERB];
        const size_t l = std::min<size_t>(2, m >> 4);
        const size_t r = std::min<size_t>(2, m & 0x0F);
        const bool reverse_l = (m >> 4) == 3;
        const bool reverse_r = (m & 0x0F) == 3;

        Buffer& buffer = *ac.buffer;
        if (buffer.len() <= 0) return;
        const size_t len = ac.buffer->len();
        if (end < start) return;
        if (!((end - start >= l + r) && (end - start <= ot::MAX_CONTEXT_LENGTH))) return;

        buffer.merge_clusters(start, std::min(buffer.idx() + 1, len));
        buffer.merge_clusters(start, end);

        // Swap the first `l` glyphs with the last `r`: rotating left by `l` moves
        // the leading glyphs to the end, then rotating the remainder right by
        // `r` brings the trailing ones to the front.
        auto infos = buffer.info_slice_mut();
        const size_t run_end = std::min(end, infos.size());
        if (start >= run_end) return;
        auto run = infos.subspan(start, run_end - start);
        const size_t n = run.size();
        std::rotate(run.begin(), run.begin() + std::ptrdiff_t(std::min(l, n)), run.end());
        if (n > l) {
            auto rest = run.subspan(0, n - l);
            std::rotate(rest.end() - std::ptrdiff_t(std::min(r, rest.size())), rest.end(),
                        rest.end());
        }

        if (reverse_l && n >= 2) {
            std::reverse(run.end() - 2, run.end());
        }
        if (reverse_r && n >= 2) {
            std::reverse(run.begin(), run.begin() + 2);
        }
    }

    static bool in_place() { return true; }
    static bool can_advance(const StateEntry& entry) { return (entry.flags & DONT_ADVANCE) == 0; }
    static bool is_action_initiable(const StateEntry& entry) {
        return (entry.flags & MARK_FIRST) != 0;
    }
    static bool is_actionable(const StateEntry& entry) { return (entry.flags & VERB) != 0; }

    /// Port of `transition`.
    void transition(const StateEntry& entry, AatApplyContext& ac) {
        const uint16_t flags = entry.flags;
        if ((flags & MARK_FIRST) != 0) start = ac.buffer->idx();
        if ((flags & MARK_LAST) != 0) end = std::min(ac.buffer->idx() + 1, ac.buffer->len());
        if ((flags & VERB) != 0 && start < end) perform_action(flags, ac);
    }
};

// ---------------------------------------------------------------------------
// Contextual
// ---------------------------------------------------------------------------

/// Port of `ContextualCtx<T>`: the mark/current substitution machine.
template <typename Kind>
struct ContextualCtx {
    using Actions = MorphActions<Kind>;
    using Table = typename Actions::Contextual;

    static constexpr uint16_t SET_MARK = 0x8000;
    static constexpr uint16_t DONT_ADVANCE = 0x4000;

    bool mark_set = false;
    size_t mark = 0;
    const Table* table = nullptr;

    /// Port of `perform_action`.
    void perform_action(const StateEntry& entry, AatApplyContext& ac) {
        const uint16_t mark_index = entry.payload_mark;
        const uint16_t current_index = entry.payload_current;

        std::optional<uint16_t> replacement;
        if (Actions::mark_action(mark_index, current_index)) {
            const auto infos = ac.buffer->glyph_infos();
            if (mark < infos.size() && infos[mark].glyph_id <= 0xFFFF) {
                replacement =
                    Actions::mark_replacement(*table, mark_index, uint16_t(infos[mark].glyph_id));
            }
        }
        if (replacement.has_value()) {
            const size_t end = std::min(ac.buffer->idx() + 1, ac.buffer->len());
            // `unsafe_to_break` walks the range (giving up past 255), and an
            // entry that does not advance can ask for the same walk again, so
            // the walk is charged to the operation budget.
            const size_t walk = end >= mark ? end - mark : 0;
            if (walk <= 255) ac.buffer->set_max_ops(ac.buffer->max_ops() - int32_t(walk));
            ac.buffer->unsafe_to_break(mark, end);
            ac.replace_glyph_inplace(mark, *replacement);
        }

        replacement.reset();
        const size_t idx = ac.buffer->len() > 0 ? std::min(ac.buffer->idx(), ac.buffer->len() - 1) : 0;
        if (Actions::current_action(mark_index, current_index)) {
            const auto infos = ac.buffer->glyph_infos();
            if (idx < infos.size() && infos[idx].glyph_id <= 0xFFFF) {
                replacement = Actions::current_replacement(*table, current_index,
                                                           uint16_t(infos[idx].glyph_id));
            }
        }
        if (replacement.has_value()) ac.replace_glyph_inplace(idx, *replacement);
    }

    static bool in_place() { return true; }
    static bool can_advance(const StateEntry& entry) { return (entry.flags & DONT_ADVANCE) == 0; }
    static bool is_action_initiable(const StateEntry& entry) {
        return (entry.flags & SET_MARK) != 0;
    }
    static bool is_actionable(const StateEntry& entry) {
        return Actions::mark_action(entry.payload_mark, entry.payload_current) ||
               Actions::current_action(entry.payload_mark, entry.payload_current);
    }

    /// Port of `transition`.
    void transition(const StateEntry& entry, AatApplyContext& ac) {
        // CoreText applies neither substitution at end-of-text unless a mark was
        // explicitly set.
        if (ac.buffer->idx() == ac.buffer->len() && !mark_set) return;
        if (is_actionable(entry)) perform_action(entry, ac);
        if ((entry.flags & SET_MARK) != 0) {
            mark_set = true;
            mark = ac.buffer->idx();
        }
    }
};

// ---------------------------------------------------------------------------
// Ligature
// ---------------------------------------------------------------------------

/// Port of `LigatureCtx<T>`.
template <typename Kind>
struct LigatureCtx {
    using Actions = MorphActions<Kind>;
    using Table = typename Actions::Ligature;

    static constexpr uint16_t SET_COMPONENT = 0x8000;
    static constexpr uint16_t DONT_ADVANCE = 0x4000;

    static constexpr uint32_t ACTION_LAST = 0x80000000u;
    static constexpr uint32_t ACTION_STORE = 0x40000000u;
    static constexpr uint32_t ACTION_OFFSET = 0x3FFFFFFFu;

    const Table* table = nullptr;
    size_t match_length = 0;
    std::array<size_t, LIGATURE_MAX_MATCHES> match_positions{};

    static bool in_place() { return false; }
    static bool can_advance(const StateEntry& entry) { return (entry.flags & DONT_ADVANCE) == 0; }
    static bool is_action_initiable(const StateEntry& entry) {
        return (entry.flags & SET_COMPONENT) != 0;
    }
    static bool is_actionable(const StateEntry& entry) {
        return Actions::action_start(entry).has_value();
    }

    /// Port of `perform_action`.
    void perform_action(size_t action_index, AatApplyContext& ac) {
        Buffer& buffer = *ac.buffer;
        const size_t end = buffer.out_len();

        if (match_length == 0) return;
        if (buffer.idx() >= buffer.len()) return;  // "TODO: Work on previous instead?"

        size_t cursor = match_length;
        uint32_t ligature_idx = 0;
        while (true) {
            if (cursor == 0) {
                // Stack underflow: clear the stack.
                match_length = 0;
                break;
            }
            cursor -= 1;
            if (!buffer.move_to(match_positions[cursor % LIGATURE_MAX_MATCHES])) return;

            const auto action_opt = Actions::action(*table, action_index);
            if (!action_opt.has_value()) break;
            const uint32_t action = *action_opt;

            uint32_t uoffset = action & ACTION_OFFSET;
            if ((uoffset & 0x20000000u) != 0) uoffset |= 0xC0000000u;  // sign-extend
            const int64_t offset = int64_t(int32_t(uoffset));

            const auto* cur = buffer.cur(0);
            if (cur == nullptr) break;
            const auto component = Actions::component(*table, cur->glyph_id, int32_t(offset));
            if (!component.has_value()) break;
            const uint32_t next = ligature_idx + uint32_t(*component);
            if (next < ligature_idx) break;
            ligature_idx = next;

            if ((action & (ACTION_STORE | ACTION_LAST)) != 0) {
                const auto lig = Actions::ligature(*table, ligature_idx);
                if (!lig.has_value()) break;
                ac.replace_glyph(*lig);
                const size_t lig_end =
                    match_positions[(match_length - 1) % LIGATURE_MAX_MATCHES] + 1;
                // Delete the rest of the matched components, back to front.
                while (match_length - 1 > cursor) {
                    match_length -= 1;
                    if (!buffer.move_to(match_positions[match_length % LIGATURE_MAX_MATCHES])) {
                        return;
                    }
                    ac.delete_glyph();
                }
                if (!buffer.move_to(lig_end)) return;
                buffer.merge_out_clusters(match_positions[cursor % LIGATURE_MAX_MATCHES],
                                          buffer.out_len());
            }

            action_index = Actions::next_action(action_index);
            if ((action & ACTION_LAST) != 0) break;
        }

        if (!buffer.move_to(end)) return;
    }

    /// Port of `transition`.
    void transition(const StateEntry& entry, AatApplyContext& ac) {
        if ((entry.flags & SET_COMPONENT) != 0) {
            // Never record the same output index twice; `DontAdvance` can ask
            // for it.
            if (match_length != 0 &&
                match_positions[(match_length - 1) % LIGATURE_MAX_MATCHES] == ac.buffer->out_len()) {
                match_length -= 1;
            }
            match_positions[match_length % LIGATURE_MAX_MATCHES] = ac.buffer->out_len();
            match_length += 1;
        }
        if (const auto action_index = Actions::action_start(entry); action_index.has_value()) {
            perform_action(*action_index, ac);
        }
    }
};

// ---------------------------------------------------------------------------
// Insertion
// ---------------------------------------------------------------------------

/// Port of `InsertionCtx`.
///
/// The entry shape is the same for both tables (`InsertionEntryData`), and the
/// payload words sit in the same place, so this one is not templated on the kind.
struct InsertionCtx {
    static constexpr uint16_t SET_MARK = 0x8000;
    static constexpr uint16_t DONT_ADVANCE = 0x4000;
    static constexpr uint16_t CURRENT_INSERT_BEFORE = 0x0800;
    static constexpr uint16_t MARKED_INSERT_BEFORE = 0x0400;
    static constexpr uint16_t CURRENT_INSERT_COUNT = 0x03E0;
    static constexpr uint16_t MARKED_INSERT_COUNT = 0x001F;

    /// The glyph array, whichever table supplied it.
    const std::vector<uint16_t>* glyphs = nullptr;
    uint32_t mark = 0;

    /// Port of `perform_action`.
    void perform_action(const StateEntry& entry, AatApplyContext& ac) {
        Buffer& buffer = *ac.buffer;
        const uint16_t flags = entry.flags;
        // Both tables store `(current, marked)` in the two payload words.
        const uint16_t current_index = entry.payload_mark;
        const uint16_t marked_index = entry.payload_current;
        const size_t mark_loc = buffer.out_len();

        if (marked_index != 0xFFFF) {
            const size_t count = flags & MARKED_INSERT_COUNT;
            buffer.set_max_ops(buffer.max_ops() - int32_t(count));
            if (buffer.max_ops() <= 0) return;

            const size_t start = marked_index;
            const bool before = (flags & MARKED_INSERT_BEFORE) != 0;

            const size_t end = buffer.out_len();
            if (!buffer.move_to(mark)) return;

            if (buffer.idx() < buffer.len() && !before) buffer.copy_glyph();

            // TODO: the KashidaLike setting is ignored, as upstream does.
            for (size_t i = 0; i < count; ++i) {
                const size_t ix = start + i;
                if (ix >= glyphs->size()) return;
                ac.output_glyph((*glyphs)[ix]);
            }

            if (buffer.idx() < buffer.len() && !before) buffer.skip_glyph();

            if (!buffer.move_to(end + count)) return;

            buffer.unsafe_to_break_from_outbuffer(mark, std::min(buffer.idx() + 1, buffer.len()));
        }

        if ((flags & SET_MARK) != 0) mark = uint32_t(mark_loc);

        if (current_index != 0xFFFF) {
            const size_t count = (flags & CURRENT_INSERT_COUNT) >> 5;
            buffer.set_max_ops(buffer.max_ops() - int32_t(count));
            if (buffer.max_ops() < 0) return;

            const size_t start = current_index;
            const bool before = (flags & CURRENT_INSERT_BEFORE) != 0;
            const size_t end = buffer.out_len();

            if (buffer.idx() < buffer.len() && !before) buffer.copy_glyph();

            for (size_t i = 0; i < count; ++i) {
                const size_t ix = start + i;
                if (ix >= glyphs->size()) return;
                ac.output_glyph((*glyphs)[ix]);
            }

            if (buffer.idx() < buffer.len() && !before) buffer.skip_glyph();

            // `DontAdvance` asks for the cursor to land on the first inserted
            // glyph rather than past it; see HarfBuzz issue 1224.
            if (!buffer.move_to((flags & DONT_ADVANCE) != 0 ? end : end + count)) return;
        }
    }

    static bool in_place() { return false; }
    static bool can_advance(const StateEntry& entry) { return (entry.flags & DONT_ADVANCE) == 0; }
    static bool is_action_initiable(const StateEntry& entry) {
        return (entry.flags & SET_MARK) != 0;
    }
    static bool is_actionable(const StateEntry& entry) {
        const uint16_t current_index = entry.payload_mark;
        const uint16_t marked_index = entry.payload_current;
        return (entry.flags & (CURRENT_INSERT_COUNT | MARKED_INSERT_COUNT)) != 0 &&
               (current_index != 0xFFFF || marked_index != 0xFFFF);
    }

    /// Port of `transition`.
    void transition(const StateEntry& entry, AatApplyContext& ac) {
        if (entry.payload_current != 0xFFFF || entry.payload_mark != 0xFFFF) {
            perform_action(entry, ac);
            return;
        }
        if ((entry.flags & SET_MARK) != 0) mark = uint32_t(ac.buffer->out_len());
    }
};

// ---------------------------------------------------------------------------
// The driver
// ---------------------------------------------------------------------------

/// The three things a kind's context must provide.
template <typename Ctx>
concept DriverContext = requires(Ctx& ctx, const StateEntry& entry, AatApplyContext& ac) {
    { Ctx::in_place() } -> std::convertible_to<bool>;
    { Ctx::can_advance(entry) } -> std::convertible_to<bool>;
    { Ctx::is_action_initiable(entry) } -> std::convertible_to<bool>;
    { Ctx::is_actionable(entry) } -> std::convertible_to<bool>;
    ctx.transition(entry, ac);
};

/// Port of `drive`: the shared state machine.
///
/// The per-kind differences are entirely in `Ctx`: whether output is in place,
/// which flags count as actions, and what a transition does.
template <typename Ctx, typename Machine>
void drive(const MorphMachine<Machine>& machine, Ctx& ctx, AatApplyContext& ac) {
    Buffer& buffer = *ac.buffer;
    if (!Ctx::in_place()) buffer.clear_output();

    int32_t state = START_OF_TEXT;
    std::optional<size_t> last_range;
    if (ac.range_flags != nullptr && ac.range_flags->size() > 1) last_range = 0;

    const bool start_state_safe_to_break_eot =
        (ac.start_end_safe_to_break & (uint64_t(1) << START_OF_TEXT)) != 0;
    buffer.set_idx(0);

    bool done = false;
    while (!done) {
        // Per-cluster feature filtering: skip a glyph whose cluster falls in a
        // range this subtable's flags do not cover.
        if (ac.range_flags != nullptr && last_range.has_value()) {
            size_t range = *last_range;
            if (buffer.idx() < buffer.len()) {
                const auto* cur = buffer.cur(0);
                if (cur == nullptr) break;
                range = range_for_cluster(*ac.range_flags, range, cur->cluster);
                *last_range = range;
            }
            if (((*ac.range_flags)[range].flags & ac.subtable_flags) == 0) {
                if (buffer.idx() == buffer.len() || !buffer.allocation_successful()) break;
                state = START_OF_TEXT;
                buffer.next_glyph();
                continue;
            }
        }

        uint16_t klass = uint16_t(layout::class_::END_OF_TEXT);
        if (buffer.idx() < buffer.len()) {
            const auto* cur = buffer.cur(0);
            if (cur == nullptr) break;
            klass = morph_class(machine, cur->glyph_id, *ac.machine_class_cache);
        }

        const auto entry_opt = machine.entry(state, klass);
        if (!entry_opt.has_value()) {
            break;
        }
        const StateEntry entry = *entry_opt;
        const int32_t next_state = entry.new_state;

        // Fast path: start -> start, no action, advancing, same class.
        if (!last_range.has_value() && state == START_OF_TEXT && next_state == START_OF_TEXT &&
            start_state_safe_to_break_eot && !Ctx::is_actionable(entry) &&
            Ctx::can_advance(entry)) {
            const uint16_t old_class = klass;
            while (true) {
                ctx.transition(entry, ac);
                if (buffer.idx() >= buffer.len() || !buffer.allocation_successful()) {
                    done = true;
                    break;
                }
                buffer.next_glyph();

                uint16_t new_class = uint16_t(layout::class_::END_OF_TEXT);
                if (buffer.idx() < buffer.len()) {
                    const auto* cur = buffer.cur(0);
                    if (cur == nullptr) {
                        done = true;
                        break;
                    }
                    new_class = morph_class(machine, cur->glyph_id, *ac.machine_class_cache);
                }
                if (new_class != old_class) break;
            }
            if (done) break;
            continue;
        }

        // Upstream's four safe-to-break conditions.
        const bool is_safe_to_break =
            !Ctx::is_actionable(entry) &&
            (state == START_OF_TEXT || (!Ctx::can_advance(entry) && next_state == START_OF_TEXT) ||
             (ac.safe_to_break.has_value() &&
              ac.safe_to_break->wouldbe_matches(klass, next_state, Ctx::can_advance(entry)))) &&
            (state < 0 ? [&] {
                const auto eot = machine.entry(state, uint16_t(layout::class_::END_OF_TEXT));
                return !eot.has_value() || !Ctx::is_actionable(*eot);
            }()
                       : (state < 64 ? (ac.start_end_safe_to_break & (uint64_t(1) << state)) != 0
                                     : (ac.safe_to_break.has_value()
                                            ? ac.safe_to_break->eot_safe_high(state)
                                            : false)));

        if (!is_safe_to_break && buffer.backtrack_len() > 0 && buffer.idx() < buffer.len()) {
            buffer.unsafe_to_break_from_outbuffer(buffer.backtrack_len() - 1, buffer.idx() + 1);
        }

        ctx.transition(entry, ac);

        state = next_state;

        if (buffer.idx() >= buffer.len() || !buffer.allocation_successful()) break;

        if (Ctx::can_advance(entry)) {
            buffer.next_glyph();
        } else {
            if (buffer.max_ops() <= 0) buffer.next_glyph();
            buffer.set_max_ops(buffer.max_ops() - 1);
        }
    }

    if (!Ctx::in_place()) buffer.sync();
}

/// Port of `apply_noncontextual`: a per-glyph lookup with no machine.
void apply_noncontextual(const read_fonts::tables::aat::Lookup& lookup, AatApplyContext& ac) {
    Buffer& buffer = *ac.buffer;
    std::optional<size_t> last_range;
    if (ac.range_flags != nullptr && ac.range_flags->size() > 1) last_range = 0;

    for (size_t i = 0; i < buffer.len(); ++i) {
        // The same per-cluster filter as the driver.
        if (ac.range_flags != nullptr && last_range.has_value()) {
            size_t range = *last_range;
            const auto infos = buffer.glyph_infos();
            if (i >= infos.size()) break;
            range = range_for_cluster(*ac.range_flags, range, infos[i].cluster);
            *last_range = range;
            if (((*ac.range_flags)[range].flags & ac.subtable_flags) == 0) continue;
        }

        const auto infos = buffer.glyph_infos();
        if (i >= infos.size() || infos[i].glyph_id > 0xFFFF) continue;
        const auto replacement = lookup.value_u16(uint16_t(infos[i].glyph_id));
        if (replacement.has_value()) ac.replace_glyph_inplace(i, *replacement);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// MorphTableCache
// ---------------------------------------------------------------------------

namespace {

/// Port of `accelerate_state_machine`: the per-subtable preprocessing shared by
/// every machine kind.
template <typename Ctx, typename Machine>
std::optional<U32Set> accelerate_state_machine(const MorphMachine<Machine>& machine,
                                              const read_fonts::FontData& data,
                                              uint32_t /*num_glyphs*/,
                                              SafeToBreakAccel& accel,
                                              uint64_t& start_end_safe_to_break,
                                              SafeToBreakSubtable& slice, U32Set& glyph_set) {
    start_end_safe_to_break = collect_start_end_safe_to_break(machine);
    slice = machine.build_safe_to_break(accel, data, &Ctx::is_actionable, &Ctx::can_advance);

    // `collect_initial_glyphs`: classes whose start-state transition acts.
    //
    // `morx` bounds the count by what the state array can hold; `mort`'s classes
    // are bytes, and its `n_classes` is already the subtable's own limit.
    U32Set classes;
    const size_t reachable =
        std::is_same_v<Machine, read_fonts::tables::aat::StateTable>
            ? machine.n_classes()
            : extended_class_count(machine.n_classes(), data);
    for (size_t i = 0; i < reachable; ++i) {
        const auto entry = machine.entry(START_OF_TEXT, uint16_t(i));
        if (!entry.has_value()) continue;
        if (entry->new_state == START_OF_TEXT && !Ctx::is_action_initiable(*entry) &&
            !Ctx::is_actionable(*entry)) {
            continue;
        }
        classes.insert(uint32_t(i));
    }
    const auto filter = [&classes](uint32_t klass) { return classes.contains(klass); };
    if (filter(uint32_t(layout::class_::DELETED_CLASS))) glyph_set.insert(layout::DELETED_GLYPH);
    machine.collect_glyphs(glyph_set, filter);

    // And the completer set, when the machine can be gated at all.
    if (machine.n_classes() < 4 || machine.n_classes() > 512) return std::nullopt;
    U32Set second_classes;
    U32Set visited;
    std::vector<int32_t> queue;
    visited.insert(uint32_t(START_OF_TEXT));
    queue.push_back(START_OF_TEXT);
    while (!queue.empty()) {
        const int32_t state = queue.back();
        queue.pop_back();
        for (size_t cls = 0; cls < machine.n_classes(); ++cls) {
            const auto entry = machine.entry(state, uint16_t(cls));
            if (!entry.has_value()) return std::nullopt;
            if (Ctx::is_actionable(*entry)) {
                if (cls == size_t(layout::class_::END_OF_TEXT) ||
                    cls == size_t(layout::class_::OUT_OF_BOUNDS)) {
                    return std::nullopt;
                }
                second_classes.insert(uint32_t(cls));
            }
            if (visited.insert(uint32_t(entry->new_state))) queue.push_back(entry->new_state);
        }
    }
    U32Set glyphs;
    const auto second_filter = [&second_classes](uint32_t klass) {
        return second_classes.contains(klass);
    };
    if (second_filter(uint32_t(layout::class_::DELETED_CLASS))) glyphs.insert(layout::DELETED_GLYPH);
    machine.collect_glyphs(glyphs, second_filter);
    return glyphs;
}

} // namespace

MorphTableCache MorphTableCache::new_morx(const read_fonts::tables::morx::Morx& morx,
                                          uint32_t num_glyphs) {
    MorphTableCache cache;
    const auto chains = morx.chains();
    for (size_t chain_index = 0; chain_index < chains.size(); ++chain_index) {
        for (const auto& subtable : chains[chain_index].subtables) {
            cache.descriptors.push_back(
                MorphSubtableDescriptor{uint32_t(chain_index), subtable.coverage,
                                        subtable.sub_feature_flags});

            MorphSubtableCache sub;
            if (subtable.kind.has_value()) {
                const SubtableKind& kind = *subtable.kind;
                if (kind.rearrangement.has_value()) {
                    sub.second_set = accelerate_state_machine<RearrangementCtx>(
                        MorphMachine<read_fonts::tables::aat::ExtendedStateTable>(
                            *kind.rearrangement), subtable.body, num_glyphs, cache.safe_to_break,
                        sub.start_end_safe_to_break, sub.safe_to_break_slice, sub.glyph_set);
                } else if (kind.contextual.has_value()) {
                    sub.second_set = accelerate_state_machine<ContextualCtx<read_fonts::tables::morx::SubtableKind>>(
                        MorphMachine<read_fonts::tables::aat::ExtendedStateTable>(
                            kind.contextual->state_table), subtable.body, num_glyphs,
                        cache.safe_to_break, sub.start_end_safe_to_break,
                        sub.safe_to_break_slice, sub.glyph_set);
                } else if (kind.ligature.has_value()) {
                    sub.second_set = accelerate_state_machine<LigatureCtx<read_fonts::tables::morx::SubtableKind>>(
                        MorphMachine<read_fonts::tables::aat::ExtendedStateTable>(
                            kind.ligature->state_table), subtable.body, num_glyphs,
                        cache.safe_to_break, sub.start_end_safe_to_break,
                        sub.safe_to_break_slice, sub.glyph_set);
                } else if (kind.non_contextual.has_value()) {
                    U32SetCollector sink(sub.glyph_set);
                    kind.non_contextual->collect_glyphs(sink, [](uint32_t) { return true; });
                } else if (kind.insertion.has_value()) {
                    sub.second_set = accelerate_state_machine<InsertionCtx>(
                        MorphMachine<read_fonts::tables::aat::ExtendedStateTable>(
                            kind.insertion->state_table), subtable.body, num_glyphs,
                        cache.safe_to_break, sub.start_end_safe_to_break,
                        sub.safe_to_break_slice, sub.glyph_set);
                }
                sub.morx_kind = kind;
            }
            sub.glyph_digest = set_digest(sub.glyph_set);
            cache.subtables.push_back(std::move(sub));
        }
    }
    return cache;
}

MorphTableCache MorphTableCache::new_mort(const read_fonts::tables::mort::Mort& mort,
                                          uint32_t num_glyphs) {
    MorphTableCache cache;
    const auto chains = mort.chains();
    for (size_t chain_index = 0; chain_index < chains.size(); ++chain_index) {
        for (const auto& subtable : chains[chain_index].subtables) {
            // `mort`'s coverage is 16-bit; the shared descriptor and the apply
            // loop read the `morx` bit positions, so shift into them. This is
            // exactly `MorphSubtableCache::descriptor_mort` upstream.
            cache.descriptors.push_back(
                MorphSubtableDescriptor{uint32_t(chain_index), uint32_t(subtable.coverage) << 16,
                                        subtable.sub_feature_flags});

            MorphSubtableCache sub;
            if (subtable.kind.has_value()) {
                const auto& kind = *subtable.kind;
                if (kind.rearrangement.has_value()) {
                    sub.second_set = accelerate_state_machine<RearrangementCtx>(
                        MorphMachine(*kind.rearrangement), subtable.body, num_glyphs,
                        cache.safe_to_break, sub.start_end_safe_to_break,
                        sub.safe_to_break_slice, sub.glyph_set);
                } else if (kind.contextual.has_value()) {
                    sub.second_set =
                        accelerate_state_machine<ContextualCtx<read_fonts::tables::mort::SubtableKind>>(
                            MorphMachine(kind.contextual->state_table), subtable.body,
                            num_glyphs, cache.safe_to_break, sub.start_end_safe_to_break,
                            sub.safe_to_break_slice, sub.glyph_set);
                } else if (kind.ligature.has_value()) {
                    sub.second_set =
                        accelerate_state_machine<LigatureCtx<read_fonts::tables::mort::SubtableKind>>(
                            MorphMachine(kind.ligature->state_table), subtable.body, num_glyphs,
                            cache.safe_to_break, sub.start_end_safe_to_break,
                            sub.safe_to_break_slice, sub.glyph_set);
                } else if (kind.non_contextual.has_value()) {
                    U32SetCollector sink(sub.glyph_set);
                    kind.non_contextual->collect_glyphs(sink, [](uint32_t) { return true; });
                } else if (kind.insertion.has_value()) {
                    sub.second_set = accelerate_state_machine<InsertionCtx>(
                        MorphMachine(kind.insertion->state_table), subtable.body, num_glyphs,
                        cache.safe_to_break, sub.start_end_safe_to_break,
                        sub.safe_to_break_slice, sub.glyph_set);
                }
                sub.mort_kind = kind;
            }
            sub.glyph_digest = set_digest(sub.glyph_set);
            cache.subtables.push_back(std::move(sub));
        }
    }
    return cache;
}

// ---------------------------------------------------------------------------
// compile_flags
// ---------------------------------------------------------------------------

void compile_flags(const AatData& aat, const AatMapBuilder& builder, AatMap& m) {
    const auto has_feature = [&](uint16_t kind, uint16_t setting) {
        // `current_features` is sorted by (kind, setting).
        size_t lo = 0;
        size_t hi = builder.current_features.size();
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            const FeatureInfo& probe = builder.current_features[mid];
            const bool less = probe.kind < kind || (probe.kind == kind && probe.setting < setting);
            const bool greater = probe.kind > kind || (probe.kind == kind && probe.setting > setting);
            if (less) {
                lo = mid + 1;
            } else if (greater) {
                hi = mid;
            } else {
                return true;
            }
        }
        return false;
    };

    const auto language_matches = [&](uint16_t setting) {
        if (setting == 0) return false;
        const uint16_t index = uint16_t(setting - 1);
        const auto* ltag = aat.ltag().has_value() ? &*aat.ltag() : nullptr;
        if (ltag == nullptr) return false;
        const auto range = ltag->tag_range(index);
        if (!range.has_value()) return false;
        const size_t len = range->length;
        const size_t start = range->offset;
        const auto bytes = ltag->offset_data().bytes();
        if (start + len > bytes.size()) return false;
        return Language::matches_raw(
            std::string_view(reinterpret_cast<const char*>(bytes.data() + start), len),
                                     builder.language.has_value() ? &*builder.language : nullptr);
    };

    // Port of `compile_chain`: one chain's `RangeFlags`, shared by both tables.
    const auto compile_chain = [&](uint32_t chain_default_flags,
                                   const std::vector<read_fonts::tables::morx::Feature>& chain_features,
                                   std::vector<RangeFlags>& chain_flags) {
        // Charge this chain's feature records.
        budget_spend(m.budget, 1, int64_t(chain_features.size()));

        uint32_t flags = chain_default_flags;
        for (const auto& feature : chain_features) {
            if (has_feature(feature.feature_type, feature.feature_settings)) {
                flags &= feature.disable_flags;
                flags |= feature.enable_flags;
            } else if (feature.feature_type == layout::FEATURE_TYPE_LETTER_CASE &&
                       feature.feature_settings == layout::FEATURE_SELECTOR_SMALL_CAPS) {
                // Deprecated spelling, kept for HarfBuzz issue 1342.
                if (has_feature(layout::FEATURE_TYPE_LOWER_CASE,
                                layout::FEATURE_SELECTOR_LOWER_CASE_SMALL_CAPS)) {
                    flags &= feature.disable_flags;
                    flags |= feature.enable_flags;
                }
            } else if (feature.feature_type == layout::FEATURE_TYPE_LANGUAGE_TAG_TYPE &&
                       language_matches(feature.feature_settings)) {
                flags &= feature.disable_flags;
                flags |= feature.enable_flags;
            }
        }

        // Extend the previous range when the flags agree: the map only needs the
        // flags per cluster, so merging is output-equivalent.
        if (!chain_flags.empty() && chain_flags.back().flags == flags) {
            chain_flags.back().cluster_last = uint32_t(builder.range_last);
        } else {
            budget_spend(m.budget, 16, 1);
            chain_flags.push_back(RangeFlags{flags, uint32_t(builder.range_first),
                                             uint32_t(builder.range_last)});
        }
    };

    // Port of `if let Some(morx) = ... { } else { aat.mort.as_ref()?.chains() }`:
    // `morx` wins when present, `mort` otherwise.
    if (aat.morx().has_value()) {
        const auto chains = aat.morx()->chains();
        m.chain_flags.resize(chains.size());
        for (size_t i = 0; i < chains.size(); ++i) {
            compile_chain(chains[i].default_flags, chains[i].features, m.chain_flags[i]);
        }
        return;
    }
    if (!aat.mort().has_value()) return;

    const auto chains = aat.mort()->chains();
    m.chain_flags.resize(chains.size());
    for (size_t i = 0; i < chains.size(); ++i) {
        // `mort::Chain::features` is `morx::Feature`, the same record.
        compile_chain(chains[i].default_flags, chains[i].features, m.chain_flags[i]);
    }
}

// ---------------------------------------------------------------------------
// apply
// ---------------------------------------------------------------------------

bool apply_morx(const ShapePlan& plan, const LayoutData& layout, Scale scale,
                const AatMap& map, Buffer& buffer) {
    if (layout.aat == nullptr) return false;
    const bool has_morx = layout.aat->morx().has_value();
    const auto* cache = has_morx ? layout.aat->morx_cache() : layout.aat->mort_cache();
    if (cache == nullptr) return false;

    AatApplyContext c(plan, layout, scale, buffer);
    buffer.unsafe_to_concat(0, buffer.len());
    c.setup_buffer_glyph_set();
    c.setup_buffer_digest(cache->descriptors.size());

    uint32_t last_chain_index = UINT32_MAX;
    const std::vector<RangeFlags>* chain_flags = nullptr;

    for (size_t subtable_index = 0; subtable_index < cache->descriptors.size(); ++subtable_index) {
        const MorphSubtableDescriptor& desc = cache->descriptors[subtable_index];
        if (desc.chain_index != last_chain_index) {
            // Chain boundary: restore the buffer order, load this chain's flags.
            if (c.buffer_is_reversed) c.reverse_buffer();
            last_chain_index = desc.chain_index;
            chain_flags = desc.chain_index < map.chain_flags.size()
                              ? &map.chain_flags[desc.chain_index]
                              : nullptr;
        }
        if (chain_flags == nullptr) continue;
        c.range_flags = chain_flags;

        if (chain_flags->size() == 1 && ((*chain_flags)[0].flags & desc.sub_feature_flags) == 0) {
            continue;
        }

        const uint32_t coverage = desc.coverage;
        const bool is_all_directions = (coverage & 0x20000000u) != 0;
        const bool is_vertical = (coverage & 0x80000000u) != 0;
        if (!is_all_directions &&
            (harfrust::is_vertical(buffer.direction()) != is_vertical)) {
            continue;
        }

        const MorphSubtableCache& subtable_cache = cache->subtables[subtable_index];
        c.subtable_flags = desc.sub_feature_flags;
        c.first_set = &subtable_cache.glyph_set;
        c.first_digest = subtable_cache.glyph_digest;
        c.second_set = subtable_cache.second_set.has_value() ? &*subtable_cache.second_set : nullptr;
        c.second_set_gates = subtable_cache.second_set.has_value();
        c.machine_class_cache = const_cast<ClassCache*>(&subtable_cache.class_cache);
        c.start_end_safe_to_break = subtable_cache.start_end_safe_to_break;
        c.safe_to_break = safe_to_break_view(cache->safe_to_break, subtable_cache.safe_to_break_slice);

        if (!c.buffer_intersects_machine()) continue;
        if (!c.buffer_intersects_second()) continue;

        // The buffer is always in logical order here; decide whether to reverse
        // for this subtable and restore afterwards.
        const bool is_logical = (coverage & 0x10000000u) != 0;
        const bool is_backwards = (coverage & 0x40000000u) != 0;
        const bool reverse = is_logical ? is_backwards
                                        : (is_backwards != is_backward(buffer.direction()));
        if (reverse != c.buffer_is_reversed) c.reverse_buffer();

        if (has_morx && subtable_cache.morx_kind.has_value()) {
            const SubtableKind& kind = *subtable_cache.morx_kind;
            if (kind.rearrangement.has_value()) {
                RearrangementCtx ctx;
                drive(MorphMachine(*kind.rearrangement), ctx, c);
            } else if (kind.contextual.has_value()) {
                ContextualCtx<read_fonts::tables::morx::SubtableKind> ctx;
                ctx.table = &*kind.contextual;
                drive(MorphMachine(kind.contextual->state_table), ctx, c);
            } else if (kind.ligature.has_value()) {
                LigatureCtx<read_fonts::tables::morx::SubtableKind> ctx;
                ctx.table = &*kind.ligature;
                drive(MorphMachine(kind.ligature->state_table), ctx, c);
            } else if (kind.non_contextual.has_value()) {
                apply_noncontextual(*kind.non_contextual, c);
            } else if (kind.insertion.has_value()) {
                InsertionCtx ctx;
                ctx.glyphs = &kind.insertion->glyphs;
                drive(MorphMachine(kind.insertion->state_table), ctx, c);
            }
        } else if (!has_morx && subtable_cache.mort_kind.has_value()) {
            const auto& kind = *subtable_cache.mort_kind;
            if (kind.rearrangement.has_value()) {
                RearrangementCtx ctx;
                drive(MorphMachine(*kind.rearrangement), ctx, c);
            } else if (kind.contextual.has_value()) {
                ContextualCtx<read_fonts::tables::mort::SubtableKind> ctx;
                ctx.table = &*kind.contextual;
                drive(MorphMachine(kind.contextual->state_table), ctx, c);
            } else if (kind.ligature.has_value()) {
                LigatureCtx<read_fonts::tables::mort::SubtableKind> ctx;
                ctx.table = &*kind.ligature;
                drive(MorphMachine(kind.ligature->state_table), ctx, c);
            } else if (kind.non_contextual.has_value()) {
                apply_noncontextual(*kind.non_contextual, c);
            } else if (kind.insertion.has_value()) {
                InsertionCtx ctx;
                ctx.glyphs = &kind.insertion->glyphs;
                drive(MorphMachine(kind.insertion->state_table), ctx, c);
            }
        }
    }

    if (c.buffer_is_reversed) c.reverse_buffer();
    return true;
}

} // namespace harfrust::aat
