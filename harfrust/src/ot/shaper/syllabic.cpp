// Port of harfrust-0.16.1/src/ot/shaper/syllabic.rs
//
// Three helpers the syllabic shapers (Indic, Khmer, Myanmar) share. The dotted
// circle is the visible placeholder drawn where a syllable has a mark but no
// base; the syllable-cut recording keeps the pieces of an over-long syllable
// distinct for later passes without letting text break between them.

#include "ot/shaper/syllabic.hpp"

#include <algorithm>

#include "buffer.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"

namespace harfrust::ot {

std::optional<bool> insert_dotted_circles(const ShaperFont& font, Buffer& buffer,
                                          uint8_t broken_syllable_type,
                                          uint8_t dottedcircle_category,
                                          std::optional<uint8_t> repha_category,
                                          std::optional<uint8_t> dottedcircle_position) {
    if ((buffer.flags() & buffer_flags::DO_NOT_INSERT_DOTTED_CIRCLE) != 0) return false;

    if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_BROKEN_SYLLABLE) == 0) return false;

    const auto dottedcircle_glyph = font.nominal_glyph(0x25CC);
    if (!dottedcircle_glyph.has_value()) return false;

    GlyphInfo dottedcircle;
    dottedcircle.glyph_id = 0x25CC;
    dottedcircle.set_indic_category(dottedcircle_category);
    if (dottedcircle_position.has_value()) {
        dottedcircle.set_indic_position(*dottedcircle_position);
    }
    dottedcircle.glyph_id = *dottedcircle_glyph;

    buffer.clear_output();
    buffer.set_idx(0);
    uint8_t last_syllable = 0;
    while (buffer.idx() < buffer.len() && buffer.allocation_successful()) {
        const GlyphInfo* cur = buffer.cur(0);
        if (cur == nullptr) return std::nullopt;
        const uint8_t syllable = cur->get_syllable();
        if (last_syllable != syllable && (syllable & 0x0F) == broken_syllable_type) {
            last_syllable = syllable;

            GlyphInfo ginfo = dottedcircle;
            ginfo.cluster = cur->cluster;
            ginfo.mask = cur->mask;
            ginfo.set_syllable(cur->get_syllable());

            // Insert the dotted circle after a possible Repha.
            if (repha_category.has_value()) {
                while (buffer.idx() < buffer.len() && buffer.allocation_successful()) {
                    const GlyphInfo* c = buffer.cur(0);
                    if (c == nullptr || last_syllable != c->get_syllable() ||
                        c->get_indic_category() != *repha_category) {
                        break;
                    }
                    buffer.next_glyph();
                }
            }

            buffer.output_info(ginfo);
        } else {
            buffer.next_glyph();
        }
    }

    buffer.sync();
    return true;
}

void record_syllable_cut(Buffer& buffer, size_t start, size_t end) {
    if (end - start >= Buffer::MAX_SYLLABLE_LENGTH && !record_syllable_cut_slow(buffer, start, end)) {
        buffer.index_failed();
    }
}

bool record_syllable_cut_slow(Buffer& buffer, size_t start, size_t end) {
    const auto& infos = buffer.glyph_infos();
    const size_t len = buffer.len();
    if (start >= infos.size()) return false;
    const uint8_t syllable = infos[start].get_syllable();
    if (end == len || end >= infos.size() || infos[end].get_syllable() != syllable) {
        return true;  // Not cut.
    }

    size_t syllable_end = end;
    while (syllable_end < len && syllable_end < infos.size() &&
           infos[syllable_end].get_syllable() == syllable) {
        ++syllable_end;
    }
    const uint8_t prev_serial = start != 0 ? uint8_t(infos[start - 1].get_syllable() >> 4) : 0;
    const uint8_t last_serial = uint8_t(syllable >> 4);

    buffer.merge_clusters(start, syllable_end);

    // Alternate two serials different from both the previous syllable and the
    // serial the last piece keeps.
    uint8_t serials[2] = {0, 0};
    uint8_t serial = 1;
    for (uint8_t& value : serials) {
        while (serial == prev_serial || serial == last_serial) ++serial;
        value = serial;
        ++serial;
    }

    size_t j = 0;
    while (syllable_end - start > Buffer::MAX_SYLLABLE_LENGTH) {
        end = start + Buffer::MAX_SYLLABLE_LENGTH;
        const uint8_t value = uint8_t((serials[j] << 4) | (syllable & 0x0F));
        auto& mutable_infos = buffer.glyph_infos_mut();
        for (size_t i = start; i < end && i < mutable_infos.size(); ++i) {
            mutable_infos[i].set_syllable(value);
        }
        start = end;
        j ^= 1;
    }
    return true;
}

std::optional<bool> syllabic_clear_var(const ShapePlan& /*plan*/, const ShaperFont& /*font*/,
                                       Buffer& buffer) {
    for (GlyphInfo& info : buffer.info_slice_mut()) info.set_syllable(0);
    return false;
}

} // namespace harfrust::ot
