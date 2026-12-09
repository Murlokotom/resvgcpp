// Port of harfrust-0.16.1/src/aat/common.rs, the parts with behaviour:
// the glyph output helpers and the set accounting.

#include "aat/common.hpp"

#include <algorithm>
#include <functional>

#include "aat/layout.hpp"

namespace harfrust::aat {

void AatApplyContext::output_glyph(uint32_t glyph) {
    buffer->digest.add(glyph);
    if (using_buffer_glyph_set) buffer->glyph_set.insert(glyph);

    // An insertion machine can emit glyphs during the end-of-text transition,
    // when there is no current input glyph. `output_glyph` supports that by
    // copying the previous output glyph's metadata, so the AAT metadata applies
    // to that new glyph rather than to an index past the input buffer.
    const bool at_end = buffer->idx() == buffer->len();
    if (at_end) {
        const size_t out_len = buffer->out_len();
        buffer->output_glyph(glyph);
        if (buffer->out_len() == out_len) return;
    }

    if (glyph == layout::DELETED_GLYPH) {
        buffer->or_scratch_flags(HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED);
        GlyphInfo* info = at_end ? buffer->prev_mut() : buffer->cur_mut(0);
        if (info == nullptr) return;
        info->set_aat_deleted();
    } else if (has_glyph_classes) {
        const uint16_t props =
            layout.ot != nullptr ? layout.ot->glyph_props(glyph) : uint16_t(0);
        GlyphInfo* info = at_end ? buffer->prev_mut() : buffer->cur_mut(0);
        if (info == nullptr) return;
        info->set_glyph_props(props);
    }
    if (!at_end) buffer->output_glyph(glyph);
}

void AatApplyContext::replace_glyph(uint32_t glyph) {
    if (glyph == layout::DELETED_GLYPH) {
        buffer->or_scratch_flags(HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED);
        if (GlyphInfo* info = buffer->cur_mut(0); info != nullptr) info->set_aat_deleted();
    }

    buffer->digest.add(glyph);
    if (using_buffer_glyph_set) buffer->glyph_set.insert(glyph);
    if (has_glyph_classes) {
        if (GlyphInfo* info = buffer->cur_mut(0); info != nullptr) {
            info->set_glyph_props(layout.ot != nullptr ? layout.ot->glyph_props(glyph)
                                                       : uint16_t(0));
        }
    }
    buffer->replace_glyph(glyph);
}

void AatApplyContext::delete_glyph() {
    buffer->or_scratch_flags(HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED);
    if (GlyphInfo* info = buffer->cur_mut(0); info != nullptr) info->set_aat_deleted();
    buffer->digest.add(layout::DELETED_GLYPH);
    if (using_buffer_glyph_set) buffer->glyph_set.insert(layout::DELETED_GLYPH);
    buffer->replace_glyph(layout::DELETED_GLYPH);
}

void AatApplyContext::replace_glyph_inplace(size_t i, uint32_t glyph) {
    auto& infos = buffer->glyph_infos_mut();
    if (i >= infos.size()) return;
    GlyphInfo& info = infos[i];
    info.glyph_id = glyph;
    if (glyph == layout::DELETED_GLYPH) {
        buffer->or_scratch_flags(HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED);
        info.set_aat_deleted();
    }
    buffer->digest.add(glyph);
    if (using_buffer_glyph_set) buffer->glyph_set.insert(glyph);
    if (has_glyph_classes) {
        info.set_glyph_props(layout.ot != nullptr ? layout.ot->glyph_props(glyph) : uint16_t(0));
    }
}

size_t set_heap_bytes(const U32Set& set) {
    // One page of 512 bits plus its length and page-map entry.
    constexpr size_t PAGE_BYTES = 80;
    size_t pages = 0;
    std::optional<uint32_t> last_page;
    for (const auto& range : set.iter_ranges()) {
        const uint32_t first = range.first / 512;
        const uint32_t last = range.second / 512;
        pages += size_t(last - first) + size_t(last_page != std::optional<uint32_t>(first));
        last_page = last;
    }
    return pages * PAGE_BYTES;
}

SetDigest set_digest(const U32Set& set) {
    SetDigest digest;
    for (const auto& range : set.iter_ranges()) {
        digest.add_range(range.first, range.second);
    }
    return digest;
}

SafeToBreakSubtable empty_safe_to_break_subtable(const SafeToBreakAccel& accel) {
    SafeToBreakSubtable out;
    out.wouldbe_start = uint32_t(accel.wouldbe.size());
    out.wouldbe_end = uint32_t(accel.wouldbe.size());
    out.eot_tail_start = uint32_t(accel.eot_tail.size());
    out.eot_tail_end = uint32_t(accel.eot_tail.size());
    return out;
}

std::optional<SafeToBreak> safe_to_break_view(const SafeToBreakAccel& accel,
                                              const SafeToBreakSubtable& subtable) {
    const size_t wouldbe_start = subtable.wouldbe_start;
    const size_t wouldbe_end = subtable.wouldbe_end;
    const size_t eot_tail_start = subtable.eot_tail_start;
    const size_t eot_tail_end = subtable.eot_tail_end;
    if (wouldbe_start > wouldbe_end || wouldbe_end > accel.wouldbe.size()) return std::nullopt;
    if (eot_tail_start > eot_tail_end || eot_tail_end > accel.eot_tail.size()) return std::nullopt;
    return SafeToBreak(uint32_t(wouldbe_end - wouldbe_start),
                       std::span<const int32_t>(accel.wouldbe).subspan(wouldbe_start,
                                                                      wouldbe_end - wouldbe_start),
                       std::span<const uint64_t>(accel.eot_tail)
                           .subspan(eot_tail_start, eot_tail_end - eot_tail_start));
}

SafeToBreakSubtable build_legacy_safe_to_break(SafeToBreakAccel& accel,
                                               const read_fonts::tables::aat::StateTable& machine,
                                               EntryPredicate is_actionable,
                                               EntryPredicate can_advance) {
    const size_t n_classes = machine.n_classes();
    const size_t wouldbe_start = accel.wouldbe.size();
    const size_t eot_tail_start = accel.eot_tail.size();

    // `wouldbe_len = n_classes.max(OUT_OF_BOUNDS + 1).min(1 << 8)`.
    const size_t wouldbe_len = std::min(std::max(n_classes, size_t(2)), size_t(1) << 8);
    accel.wouldbe.reserve(wouldbe_start + wouldbe_len);
    for (size_t cls = 0; cls < wouldbe_len; ++cls) {
        const auto entry = machine.entry(START_OF_TEXT, uint8_t(cls));
        if (entry.has_value() && !is_actionable(*entry)) {
            accel.wouldbe.push_back(pack_wouldbe(entry->new_state, can_advance(*entry)));
        } else {
            accel.wouldbe.push_back(WOULDBE_NONE);
        }
    }

    if (n_classes > 0) {
        // The state array is the bytes from its offset to the table end, one
        // byte per cell.
        const auto state_array = machine.state_array();
        const size_t n_cells =
            machine.state_array_offset() <= state_array.len()
                ? state_array.len() - machine.state_array_offset()
                : 0;
        const size_t n_rows = std::min((n_cells + n_classes - 1) / n_classes,
                                       size_t(0x10000));
        if (n_rows > 64) {
            const size_t tail_start = accel.eot_tail.size();
            accel.eot_tail.resize(tail_start + (n_rows - 64 + 63) / 64, 0);
            for (size_t state = 64; state < n_rows; ++state) {
                const auto entry = machine.entry(int32_t(state), 0);  // END_OF_TEXT
                if (entry.has_value() && !is_actionable(*entry)) {
                    const size_t ix = state - 64;
                    accel.eot_tail[tail_start + ix / 64] |= uint64_t(1) << (ix % 64);
                }
            }
        }
    }

    SafeToBreakSubtable out;
    out.wouldbe_start = uint32_t(wouldbe_start);
    out.wouldbe_end = uint32_t(accel.wouldbe.size());
    out.eot_tail_start = uint32_t(eot_tail_start);
    out.eot_tail_end = uint32_t(accel.eot_tail.size());
    return out;
}

SafeToBreakSubtable build_extended_safe_to_break(
    SafeToBreakAccel& accel, const read_fonts::tables::aat::ExtendedStateTable& machine,
    const read_fonts::FontData& data, EntryPredicate is_actionable, EntryPredicate can_advance) {
    const size_t n_classes = machine.n_classes();
    const size_t wouldbe_start = accel.wouldbe.size();
    const size_t eot_tail_start = accel.eot_tail.size();

    const size_t wouldbe_len = std::max(extended_class_count(n_classes, data), size_t(2));
    accel.wouldbe.reserve(wouldbe_start + wouldbe_len);
    for (size_t cls = 0; cls < wouldbe_len; ++cls) {
        const auto entry = machine.entry(START_OF_TEXT, uint16_t(cls));
        if (entry.has_value() && !is_actionable(*entry)) {
            accel.wouldbe.push_back(pack_wouldbe(entry->new_state, can_advance(*entry)));
        } else {
            accel.wouldbe.push_back(WOULDBE_NONE);
        }
    }

    if (n_classes > 0) {
        // The state array runs from its offset to the end of the subtable, two
        // bytes per cell.
        const size_t offset = machine.state_array_offset();
        const size_t n_cells = data.len() > offset ? (data.len() - offset) / 2 : 0;
        const size_t n_rows =
            std::min((n_cells + n_classes - 1) / n_classes, size_t(0x10000));
        if (n_rows > 64) {
            const size_t tail_start = accel.eot_tail.size();
            accel.eot_tail.resize(tail_start + (n_rows - 64 + 63) / 64, 0);
            for (size_t state = 64; state < n_rows; ++state) {
                const auto entry = machine.entry(int32_t(state), 0);  // END_OF_TEXT
                if (entry.has_value() && !is_actionable(*entry)) {
                    const size_t ix = state - 64;
                    accel.eot_tail[tail_start + ix / 64] |= uint64_t(1) << (ix % 64);
                }
            }
        }
    }

    SafeToBreakSubtable out;
    out.wouldbe_start = uint32_t(wouldbe_start);
    out.wouldbe_end = uint32_t(accel.wouldbe.size());
    out.eot_tail_start = uint32_t(eot_tail_start);
    out.eot_tail_end = uint32_t(accel.eot_tail.size());
    return out;
}

} // namespace harfrust::aat
