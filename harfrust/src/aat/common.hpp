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
#include <functional>
#include <optional>
#include <vector>

#include "aat/map.hpp"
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
    const auto klass = lookup(glyph).value_or(0x1FF);  // class::OUT_OF_BOUNDS
    cache.set(glyph, klass);
    return klass;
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
    const ClassCache* machine_class_cache = nullptr;
    uint64_t start_end_safe_to_break = 0;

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
