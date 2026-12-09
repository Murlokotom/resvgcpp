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

} // namespace harfrust::aat
