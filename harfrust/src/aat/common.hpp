// Port of harfrust-0.16.1/src/aat/common.rs
//
// What every AAT applicator shares: the apply context (a buffer cursor plus the
// caches that let a subtable be skipped cheaply) and the glyph-set helpers that
// answer "can this subtable touch this buffer at all?".
//
// The safe-to-break accelerators (`SafeToBreak*`) are *not* ported here: they
// only decide how much of a cluster may break, and the port's buffers already
// carry the unsafe-to-break flags the non-AAT paths set. A font without AAT - which
// is every corpus font - never reaches them, and the shaping result is unaffected
// by their absence. That is recorded rather than silently omitted.

#pragma once

#include <cstdint>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "aat/map.hpp"
#include "tables/aat.hpp"
#include "buffer.hpp"
#include "cache.hpp"
#include "ot/data.hpp"
#include "ot/map.hpp"
#include "plan.hpp"
#include "scale.hpp"
#include "set_digest.hpp"
#include "shaper_font.hpp"
#include "u32_set.hpp"

namespace harfrust::aat {

/// Port of `HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED` (HarfBuzz's shaper0 bit).
/// Arabic's `stch` uses the same bit upstream, so the port shares it too.
inline constexpr uint32_t HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED = 0x01000000;

/// Port of `START_OF_TEXT`.
inline constexpr int32_t START_OF_TEXT = 0;

/// Port of `ClassCache`: glyph -> state class.
using ClassCache = MappingCache;

/// Port of `get_class`: the cached class of a glyph, defaulting to the
/// out-of-bounds class when the table has none.
[[nodiscard]] inline uint16_t get_class(uint16_t glyph, ClassCache& cache,
                                        const std::function<std::optional<uint16_t>(uint16_t)>& lookup) {
    if (const auto klass = cache.get(glyph); klass.has_value()) {
        return uint16_t(*klass);
    }
    const auto klass = lookup(glyph).value_or(1);  // class::OUT_OF_BOUNDS
    cache.set(glyph, klass);
    return klass;
}

// ---------------------------------------------------------------------------
// Safe-to-break accelerators
// ---------------------------------------------------------------------------

/// Port of `WOULDBE_NONE`.
inline constexpr int32_t WOULDBE_NONE = INT32_MAX;

/// Port of `pack_wouldbe`: the signed new state shifted left, with the advance
/// bit at the bottom.
///
/// State indices come from `u16` offsets or indices, so shifting preserves the
/// sign and cannot collide with `WOULDBE_NONE`.
[[nodiscard]] inline int32_t pack_wouldbe(int32_t new_state, bool advance) {
    return (new_state << 1) | (advance ? 1 : 0);
}

/// Port of `SafeToBreakAccel`: per-table storage, one contiguous vector per
/// field, which each subtable takes a slice of.
struct SafeToBreakAccel {
    std::vector<int32_t> wouldbe;
    std::vector<uint64_t> eot_tail;
};

/// Port of `SafeToBreakSubtable`: the slice one subtable's view covers.
struct SafeToBreakSubtable {
    uint32_t wouldbe_start = 0;
    uint32_t wouldbe_end = 0;
    uint32_t eot_tail_start = 0;
    uint32_t eot_tail_end = 0;

    /// Port of `SafeToBreakSubtable::accel_bytes`.
    [[nodiscard]] size_t accel_bytes() const {
        return size_t(wouldbe_end - wouldbe_start) * sizeof(int32_t) +
               size_t(eot_tail_end - eot_tail_start) * sizeof(uint64_t);
    }
};

/// Port of `SafeToBreak`: the slice of `SafeToBreakAccel` belonging to the
/// active subtable.
///
/// This drives only *glyph flags* (`unsafe-to-break`/`unsafe-to-concat`), never
/// a glyph id or a position, so a mistake here cannot change the rendered
/// pixels - it changes the granularity of break opportunities that a line
/// breaker would see.
class SafeToBreak {
public:
    SafeToBreak() = default;
    SafeToBreak(uint32_t n_classes, std::span<const int32_t> wouldbe,
                std::span<const uint64_t> eot_tail)
        : n_classes_(n_classes), wouldbe_(wouldbe), eot_tail_(eot_tail) {}

    /// Port of `wouldbe_matches`: condition 2c - would starting from the start
    /// state on this class take the same non-actionable, same-advance
    /// transition?
    [[nodiscard]] bool wouldbe_matches(uint16_t klass, int32_t next_state, bool advance) const {
        size_t cls = klass;
        if (cls >= n_classes_) cls = 1;  // class::OUT_OF_BOUNDS
        if (cls >= wouldbe_.size()) return false;
        return wouldbe_[cls] == pack_wouldbe(next_state, advance);
    }

    /// Port of `eot_safe_high`: condition 3 for states 64 and up.
    [[nodiscard]] bool eot_safe_high(int32_t state) const {
        const size_t ix = size_t(state - 64);
        const size_t word_ix = ix / 64;
        if (word_ix >= eot_tail_.size()) return false;
        return (eot_tail_[word_ix] & (uint64_t(1) << (ix % 64))) != 0;
    }

private:
    uint32_t n_classes_ = 0;
    std::span<const int32_t> wouldbe_;
    std::span<const uint64_t> eot_tail_;
};

/// Port of `SafeToBreakAccel::empty_subtable`.
[[nodiscard]] SafeToBreakSubtable empty_safe_to_break_subtable(const SafeToBreakAccel& accel);

/// Port of `SafeToBreakAccel::subtable`.
[[nodiscard]] std::optional<SafeToBreak> safe_to_break_view(const SafeToBreakAccel& accel,
                                                            const SafeToBreakSubtable& subtable);

/// The `is_actionable` / `can_advance` predicates a machine's kind supplies.
using EntryPredicate = bool (*)(const read_fonts::tables::aat::StateEntry&);

/// Port of `SafeToBreakAccel::build_legacy`: the `kern` format 1 counterpart,
/// with one-byte state cells and `u8` classes.
[[nodiscard]] SafeToBreakSubtable build_legacy_safe_to_break(
    SafeToBreakAccel& accel, const read_fonts::tables::aat::StateTable& machine,
    EntryPredicate is_actionable, EntryPredicate can_advance);

/// Port of `SafeToBreakAccel::build_extended`: the `morx`/`kerx` form.
[[nodiscard]] SafeToBreakSubtable build_extended_safe_to_break(
    SafeToBreakAccel& accel, const read_fonts::tables::aat::ExtendedStateTable& machine,
    const read_fonts::FontData& data, EntryPredicate is_actionable, EntryPredicate can_advance);

/// Port of `collect_start_end_safe_to_break`: which of states 0..63 have no
/// actionable end-of-text transition.
template <typename Machine>
[[nodiscard]] uint64_t collect_start_end_safe_to_break(const Machine& machine) {
    uint64_t result = 0;
    for (int32_t state = 0; state < 64; ++state) {
        const auto entry = machine.entry(state, 0);  // class::END_OF_TEXT
        const bool bit = !entry.has_value() || (entry->flags & 0x3FFF) == 0;
        if (bit) result |= uint64_t(1) << state;
    }
    return result;
}

/// Port of `extended_class_count`: how many columns of the extended state table
/// at the start of `data` can hold an entry.
///
/// `n_classes` is not checked against the state array, which runs from its
/// offset to the end of the subtable; a column past its end fails `entry()` in
/// every state. Classes are u16 values, so columns past 0x10000 are unreachable.
[[nodiscard]] inline size_t extended_class_count(size_t n_classes, const read_fonts::FontData& data) {
    // `StateTableParts::read` is the 16-byte extended header: n_classes, then
    // three offsets. Only the state array offset is needed here.
    const auto state_off = data.read_u32(8);
    size_t n_cells = 0;
    if (state_off.has_value() && data.len() > *state_off) {
        n_cells = (data.len() - *state_off) / 2;
    }
    size_t out = std::min(n_classes, n_cells);
    return std::min(out, size_t(1) << 16);
}

/// Port of `AatApplyContext`.
///
/// C++ deviation: Rust borrows the plan, layout and buffer; the port stores
/// pointers and keeps the same member names, because the applicators read them
/// directly.
class AatApplyContext {
public:
    AatApplyContext(const ShapePlan& plan, const harfrust::LayoutData& layout, Scale scale,
                    harfrust::Buffer& buffer)
        : plan(&plan),
          layout(layout),
          scale(scale),
          buffer(&buffer),
          has_glyph_classes(layout.ot != nullptr && layout.ot->has_glyph_classes()),
          first_digest(SetDigest::full()) {}

    const ShapePlan* plan = nullptr;
    harfrust::LayoutData layout;
    Scale scale;
    harfrust::Buffer* buffer = nullptr;
    bool has_glyph_classes = false;
    std::optional<std::vector<RangeFlags>> range_flags_storage;
    const std::vector<RangeFlags>* range_flags = nullptr;
    ot::Mask subtable_flags = 0;
    bool buffer_is_reversed = false;

    // Caches.
    bool using_buffer_glyph_set = false;
    bool using_buffer_digest = false;
    const U32Set* first_set = nullptr;
    SetDigest first_digest;
    const U32Set* second_set = nullptr;
    bool second_set_gates = false;
    ClassCache* machine_class_cache = nullptr;
    uint64_t start_end_safe_to_break = 0;
    /// Port of `AatApplyContext::safe_to_break`: this subtable's slice.
    std::optional<SafeToBreak> safe_to_break;

    /// Port of `scale_x`.
    [[nodiscard]] int32_t scale_x(int32_t value) const { return scale.scale_x(value); }
    /// Port of `scale_y`.
    [[nodiscard]] int32_t scale_y(int32_t value) const { return scale.scale_y(value); }

    /// Port of `reverse_buffer`.
    void reverse_buffer() {
        buffer->reverse();
        buffer_is_reversed = !buffer_is_reversed;
    }

    /// Port of `setup_buffer_glyph_set`: only worth building for a run long
    /// enough that the set pays for itself.
    void setup_buffer_glyph_set() {
        using_buffer_glyph_set = buffer->len() >= 4;
        if (using_buffer_glyph_set) buffer->update_glyph_set();
    }

    /// Port of `setup_buffer_digest`.
    void setup_buffer_digest(size_t subtable_count) {
        using_buffer_digest = subtable_count >= MIN_DIGESTED_SUBTABLES;
        if (using_buffer_digest) buffer->update_digest();
    }

    /// Port of `buffer_intersects_machine`.
    [[nodiscard]] bool buffer_intersects_machine() const {
        if (first_set == nullptr) return true;
        if (using_buffer_digest && !buffer->digest.may_intersect(first_digest)) return false;
        if (using_buffer_glyph_set) return buffer->glyph_set.intersects_set(*first_set);
        for (const GlyphInfo& info : buffer->glyph_infos()) {
            if (first_set->contains(info.glyph_id)) return true;
        }
        return false;
    }

    /// Port of `buffer_intersects_second`.
    [[nodiscard]] bool buffer_intersects_second() const {
        if (!second_set_gates || second_set == nullptr) return true;
        if (using_buffer_glyph_set) return buffer->glyph_set.intersects_set(*second_set);
        for (const GlyphInfo& info : buffer->glyph_infos()) {
            if (second_set->contains(info.glyph_id)) return true;
        }
        return false;
    }

    /// Port of `output_glyph`.
    void output_glyph(uint32_t glyph);

    /// Port of `replace_glyph`.
    void replace_glyph(uint32_t glyph);

    /// Port of `delete_glyph`.
    void delete_glyph();

    /// Port of `replace_glyph_inplace`.
    void replace_glyph_inplace(size_t i, uint32_t glyph);

private:
    /// Tables with fewer subtables than this skip the buffer digest.
    static constexpr size_t MIN_DIGESTED_SUBTABLES = 4;
};

/// Port of `set_heap_bytes`: the heap a `U32Set` keeps, charged to a table's
/// preprocessing budget. A page is 512 bits; upstream charges 80 bytes per page.
[[nodiscard]] size_t set_heap_bytes(const U32Set& set);

/// Port of `set_digest`.
[[nodiscard]] SetDigest set_digest(const U32Set& set);

} // namespace harfrust::aat
