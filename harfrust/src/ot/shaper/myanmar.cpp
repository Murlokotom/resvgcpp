// Port of harfrust-0.16.1/src/ot/shaper/myanmar.rs
//
// Myanmar shares the Indic category table and positions, but has its own
// reordering: a single pass that assigns each glyph a position (AFTER_MAIN for a
// reph, PRE_C before the base, BASE_C, then a small state machine over the tail)
// and then sorts by it. The state machine is the part that cannot be simplified:
// below-base vowels move to AFTER_SUB once anything other than an asat follows.

#include "ot/shaper/myanmar.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "buffer.hpp"
#include "buffer_glyph.hpp"
#include "ot/shaper/indic.hpp"
#include "ot/shaper/indic_table.hpp"
#include "ot/shaper/myanmar_machine.hpp"
#include "ot/shaper/mod.hpp"
#include "ot/shaper/syllabic.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust::ot {

using indic_category::OT_As;
using indic_category::OT_DOTTEDCIRCLE;
using indic_category::OT_H;
using indic_category::OT_MR;
using indic_category::OT_Ra;
using indic_category::OT_VBlw;
using indic_category::OT_VPre;
using indic_category::OT_VS;

using indic_position::POS_AFTER_MAIN;
using indic_position::POS_AFTER_SUB;
using indic_position::POS_BASE_C;
using indic_position::POS_BEFORE_SUB;
using indic_position::POS_BELOW_C;
using indic_position::POS_PRE_C;
using indic_position::POS_PRE_M;

namespace {

/// Port of `MYANMAR_FEATURES`: four basic features applied one at a time after
/// reordering, then four applied together after clearing syllables.
constexpr std::array<const char*, 8> MYANMAR_FEATURES = {
    "rphf", "pref", "blwf", "pstf",
    "pres", "abvs", "blws", "psts",
};

/// Port of `setup_syllables`.
std::optional<bool> setup_syllables_myanmar(const ShapePlan& /*plan*/,
                                            const ShaperFont& /*font*/, Buffer& buffer) {
    myanmar_machine::find_syllables_myanmar(buffer);

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        record_syllable_cut(buffer, start, end);
        buffer.unsafe_to_break(start, end);
        start = end;
        end = buffer.next_syllable(start);
    }

    return false;
}

/// Port of `initial_reordering_consonant_syllable`.
///
/// Rules from:
/// https://docs.microsoft.com/en-us/typography/script-development/myanmar
void initial_reordering_consonant_syllable(size_t start, size_t end, Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    const size_t live = std::min({end, infos.size(), buffer.len()});

    size_t base = end;
    bool has_reph = false;

    {
        size_t limit = start;
        if (start + 3 <= end && infos[start].get_myanmar_category() == OT_Ra &&
            infos[start + 1].get_myanmar_category() == OT_As &&
            infos[start + 2].get_myanmar_category() == OT_H) {
            limit += 3;
            base = start;
            has_reph = true;
        }

        if (!has_reph) base = limit;

        for (size_t i = limit; i < live; ++i) {
            if (indic_is_consonant(infos[i])) {
                base = i;
                break;
            }
        }
    }

    // Reorder!
    {
        size_t i = start;
        const size_t reph_extent = start + (has_reph ? 3 : 0);
        while (i < reph_extent && i < live) {
            infos[i].set_indic_position(POS_AFTER_MAIN);
            ++i;
        }

        while (i < base && i < live) {
            infos[i].set_indic_position(POS_PRE_C);
            ++i;
        }

        if (i < end && i < live) {
            infos[i].set_indic_position(POS_BASE_C);
            ++i;
        }

        uint8_t pos = POS_AFTER_MAIN;
        // The following loop implements all of Myanmar's reordering.
        for (; i < live; ++i) {
            const uint8_t cat = infos[i].get_myanmar_category();

            // Pre-base reordering.
            if (cat == OT_MR) {
                infos[i].set_indic_position(POS_PRE_C);
                continue;
            }

            // Left matra.
            if (cat == OT_VPre) {
                infos[i].set_indic_position(POS_PRE_M);
                continue;
            }

            // A variation selector copies the preceding glyph's position.
            if (cat == OT_VS) {
                const uint8_t t = i > 0 ? infos[i - 1].get_indic_position() : POS_AFTER_MAIN;
                infos[i].set_indic_position(t);
                continue;
            }

            if (pos == POS_AFTER_MAIN && cat == OT_VBlw) {
                pos = POS_BELOW_C;
                infos[i].set_indic_position(pos);
                continue;
            }

            if (pos == POS_BELOW_C && cat == indic_category::OT_A) {
                infos[i].set_indic_position(POS_BEFORE_SUB);
                continue;
            }

            if (pos == POS_BELOW_C && cat == OT_VBlw) {
                infos[i].set_indic_position(pos);
                continue;
            }

            if (pos == POS_BELOW_C && cat != indic_category::OT_A) {
                pos = POS_AFTER_SUB;
                infos[i].set_indic_position(pos);
                continue;
            }

            infos[i].set_indic_position(pos);
        }
    }

    buffer.sort(start, std::min(end, live), [](const GlyphInfo& a, const GlyphInfo& b) {
        return a.get_indic_position() > b.get_indic_position();
    });

    // Flip the left-matra sequence.
    size_t first_left_matra = end;
    size_t last_left_matra = end;

    for (size_t i = start; i < live; ++i) {
        if (infos[i].get_indic_position() == POS_PRE_M) {
            if (first_left_matra == end) first_left_matra = i;
            last_left_matra = i;
        }
    }

    // https://github.com/harfbuzz/harfbuzz/issues/3863
    if (first_left_matra < last_left_matra) {
        buffer.reverse_range(first_left_matra, last_left_matra + 1);
        size_t i = first_left_matra;
        for (size_t j = i; j <= last_left_matra && j < live; ++j) {
            if (infos[j].get_myanmar_category() == OT_VPre) {
                buffer.reverse_range(i, j + 1);
                i = j + 1;
            }
        }
    }
}

/// Port of `reorder_syllable_myanmar`.
void reorder_syllable_myanmar(size_t start, size_t end, Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    if (start >= infos.size()) {
        buffer.index_failed();
        return;
    }

    const uint8_t type = uint8_t(infos[start].get_syllable() & 0x0F);
    switch (type) {
        // 0 ConsonantSyllable, 2 BrokenCluster (dotted circles are already in).
        case 0:
        case 2:
            initial_reordering_consonant_syllable(start, end, buffer);
            break;
        // 1 PunctuationCluster, 3 NonMyanmarCluster.
        case 1:
        case 3:
            break;
        default:
            buffer.index_failed();
            break;
    }
}

/// Port of `reorder_myanmar`: the pause after `locl`/`ccmp`.
std::optional<bool> reorder_myanmar(const ShapePlan& /*plan*/, const ShaperFont& font,
                                    Buffer& buffer) {
    bool ret = false;

    if (insert_dotted_circles(font, buffer,
                              uint8_t(myanmar_machine::SyllableType::BrokenCluster),
                              OT_DOTTEDCIRCLE, std::nullopt, std::nullopt)
            .value_or(false)) {
        ret = true;
    }

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        reorder_syllable_myanmar(start, end, buffer);
        start = end;
        end = buffer.next_syllable(start);
    }

    return ret;
}

/// Port of `setup_masks`: no masks, only the category each glyph gets.
void setup_masks_myanmar(const ShapePlan& /*plan*/, Buffer& buffer) {
    for (GlyphInfo& info : buffer.info_slice_mut()) {
        const auto [cat, pos] = indic_table::get_categories(info.glyph_id);
        (void)pos;
        info.set_myanmar_category(cat);
    }
}

} // namespace

/// Port of `collect_features`.
void collect_features_myanmar(void* planner_ptr) {
    using feature_flags::F_MANUAL_ZWJ;
    using feature_flags::F_PER_SYLLABLE;

    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);

    // Do this before any lookups have been applied.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(setup_syllables_myanmar));

    planner.ot_map.enable_feature(indic_feature_tag("locl"), F_PER_SYLLABLE, 1);
    // The Indic specs do not require ccmp, but a font that uses it does so at
    // the beginning.
    planner.ot_map.enable_feature(indic_feature_tag("ccmp"), F_PER_SYLLABLE, 1);

    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(reorder_myanmar));

    for (size_t i = 0; i < 4; ++i) {
        planner.ot_map.enable_feature(indic_feature_tag(MYANMAR_FEATURES[i]),
                                      F_MANUAL_ZWJ | F_PER_SYLLABLE, 1);
        planner.ot_map.add_gsub_pause(nullptr);
    }

    // Don't need syllables anymore.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(syllabic_clear_var));

    for (size_t i = 4; i < MYANMAR_FEATURES.size(); ++i) {
        planner.ot_map.enable_feature(indic_feature_tag(MYANMAR_FEATURES[i]), F_MANUAL_ZWJ, 1);
    }
}

/// Port of `MYANMAR_SHAPER`.
const OtShaper MYANMAR_SHAPER{
    .collect_features = collect_features_myanmar,
    .override_features = nullptr,
    .create_data = nullptr,
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::ComposedDiacriticsNoShortCircuit,
    .decompose = nullptr,
    .compose = nullptr,
    .setup_masks = setup_masks_myanmar,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    // Mark advances are zeroed before GPOS, as upstream does for Myanmar.
    .zero_width_marks = ZeroWidthMarks::ByGdefEarly,
    .fallback_position = false,
};

/// Port of `MYANMAR_ZAWGYI_SHAPER`: the Zawgyi encoding disables every automatic
/// step.
/// https://github.com/harfbuzz/harfbuzz/issues/1162
const OtShaper MYANMAR_ZAWGYI_SHAPER{
    .collect_features = nullptr,
    .override_features = nullptr,
    .create_data = nullptr,
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::None,
    .decompose = nullptr,
    .compose = nullptr,
    .setup_masks = nullptr,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::None,
    .fallback_position = false,
};

} // namespace harfrust::ot
