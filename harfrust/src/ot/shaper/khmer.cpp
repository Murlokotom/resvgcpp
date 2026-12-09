// Port of harfrust-0.16.1/src/ot/shaper/khmer.rs
//
// Khmer uses the Indic category table (only the syllable categories, not the
// positions) and its own ragel machine. The interesting part is the subscript
// rules: a COENG + RO pair moves to the front and takes `pref`, and everything
// after it takes `cfar`, which is how MS Khmer fonts tell the two orders apart.

#include "ot/shaper/khmer.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

#include "buffer.hpp"
#include "buffer_glyph.hpp"
#include "normalize.hpp"
#include "ot/shaper/indic.hpp"
#include "ot/shaper/indic_table.hpp"
#include "ot/shaper/khmer_machine.hpp"
#include "ot/shaper/mod.hpp"
#include "ot/shaper/syllabic.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

using indic_category::OT_DOTTEDCIRCLE;
using indic_category::OT_H;
using indic_category::OT_Ra;
using indic_category::OT_Repha;
using indic_category::OT_VPre;

namespace khmer_feature {
/// Must be in the same order as `KHMER_FEATURES`.
inline constexpr size_t PREF = 0;
inline constexpr size_t BLWF = 1;
inline constexpr size_t ABVF = 2;
inline constexpr size_t PSTF = 3;
inline constexpr size_t CFAR = 4;
} // namespace khmer_feature

namespace {

/// Port of `KHMER_FEATURES`.
struct KhmerFeature {
    const char* tag;
    uint32_t flags;
};

/// Port of `KHMER_FEATURES`. The flags are the same two combinations `indic.hpp`
/// already spells out; `khmer.cpp` asserts them against `ot/map.hpp`.
constexpr std::array<KhmerFeature, 9> KHMER_FEATURES = {{
    // Basic features: applied all at once before reordering, per syllable.
    {"pref", indic_feature_flags::F_MANUAL_JOINERS | indic_feature_flags::F_PER_SYLLABLE},
    {"blwf", indic_feature_flags::F_MANUAL_JOINERS | indic_feature_flags::F_PER_SYLLABLE},
    {"abvf", indic_feature_flags::F_MANUAL_JOINERS | indic_feature_flags::F_PER_SYLLABLE},
    {"pstf", indic_feature_flags::F_MANUAL_JOINERS | indic_feature_flags::F_PER_SYLLABLE},
    {"cfar", indic_feature_flags::F_MANUAL_JOINERS | indic_feature_flags::F_PER_SYLLABLE},
    // Other features: applied all at once after clearing syllables.
    {"pres", indic_feature_flags::F_GLOBAL_MANUAL_JOINERS},
    {"abvs", indic_feature_flags::F_GLOBAL_MANUAL_JOINERS},
    {"blws", indic_feature_flags::F_GLOBAL_MANUAL_JOINERS},
    {"psts", indic_feature_flags::F_GLOBAL_MANUAL_JOINERS},
}};

} // namespace

namespace {

/// Port of `KhmerShapePlan::new`.
KhmerShapePlan make_khmer_plan(const ShapePlan& plan) {
    KhmerShapePlan out;
    for (size_t i = 0; i < KHMER_FEATURES.size(); ++i) {
        out.mask_array[i] = (KHMER_FEATURES[i].flags & feature_flags::F_GLOBAL) != 0
                                ? 0
                                : plan.ot_map.get_1_mask(indic_feature_tag(KHMER_FEATURES[i].tag));
    }
    return out;
}

/// Port of `setup_syllables`.
std::optional<bool> setup_syllables_khmer(const ShapePlan& /*plan*/, const ShaperFont& /*font*/,
                                          Buffer& buffer) {
    khmer_machine::find_syllables_khmer(buffer);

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

/// Port of `reorder_consonant_syllable`.
///
/// Rules from:
/// https://docs.microsoft.com/en-us/typography/script-development/devanagari
void reorder_consonant_syllable(const KhmerShapePlan& plan, size_t start, size_t end,
                                Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    const size_t live = std::min({end, infos.size(), buffer.len()});
    (void)live;

    // Setup masks: post-base.
    {
        const Mask mask = plan.mask_array[khmer_feature::BLWF] |
                          plan.mask_array[khmer_feature::ABVF] |
                          plan.mask_array[khmer_feature::PSTF];
        for (size_t i = start + 1; i < live; ++i) infos[i].mask |= mask;
    }

    int32_t num_coengs = 0;
    for (size_t i = start + 1; i < live; ++i) {
        // When a COENG + (Cons | IndV) combination is found (and the subscript
        // count is below two) the pair is handled by the subscript type of the
        // character after the COENG.
        //
        // Subscript Type 2: COENG + RO is reordered to immediately before the
        // base glyph, and the pair takes `pref`.
        const uint8_t cat = infos[i].get_indic_category();
        if (cat == OT_H && num_coengs < 2 && i + 1 < live) {
            num_coengs += 1;

            if (infos[i + 1].get_indic_category() == OT_Ra) {
                for (size_t k = i; k < i + 2 && k < live; ++k) {
                    infos[k].mask |= plan.mask_array[khmer_feature::PREF];
                }

                // Move the Coeng,Ro sequence to the start:
                // `rotate_right(2)` over `start..i + 2`. The pair is the last
                // two elements of that range, so rotating right by two is
                // exactly "move them to the front".
                buffer.merge_clusters(start, i + 2);
                infos = buffer.glyph_infos_mut();
                if (i + 2 <= infos.size()) {
                    std::rotate(infos.begin() + static_cast<ptrdiff_t>(start),
                                infos.begin() + static_cast<ptrdiff_t>(i),
                                infos.begin() + static_cast<ptrdiff_t>(i + 2));
                }

                // Mark the rest with `cfar`. This lets MS Khmer fonts tell
                //   U+1784,U+17D2,U+179A,U+17D2,U+1782
                // from
                //   U+1784,U+17D2,U+1782,U+17D2,U+179A
                if (plan.mask_array[khmer_feature::CFAR] != 0) {
                    for (size_t k = i + 2; k < live; ++k) {
                        infos[k].mask |= plan.mask_array[khmer_feature::CFAR];
                    }
                }

                num_coengs = 2;  // Done.
            }
        } else if (cat == OT_VPre) {
            // Reorder the left matra piece to the start: `rotate_right(1)`
            // over `start..=i`.
            buffer.merge_clusters(start, i + 1);
            infos = buffer.glyph_infos_mut();
            if (i < infos.size()) {
                std::rotate(infos.begin() + static_cast<ptrdiff_t>(start),
                            infos.begin() + static_cast<ptrdiff_t>(i),
                            infos.begin() + static_cast<ptrdiff_t>(i + 1));
            }
        }
    }
}

/// Port of `reorder_syllable_khmer`.
void reorder_syllable_khmer(const KhmerShapePlan& plan, size_t start, size_t end,
                            Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    if (start >= infos.size()) return;

    const uint8_t type = uint8_t(infos[start].get_syllable() & 0x0F);
    switch (type) {
        case 0:  // ConsonantSyllable
        case 1:  // BrokenCluster
            reorder_consonant_syllable(plan, start, end, buffer);
            break;
        case 2:  // NonKhmerCluster
            break;
        default:
            buffer.index_failed();
            break;
    }
}

/// Port of `reorder_khmer`: the pause that reorders each syllable.
std::optional<bool> reorder_khmer(const ShapePlan& plan, const ShaperFont& font,
                                  Buffer& buffer) {
    bool ret = false;

    if (insert_dotted_circles(font, buffer, uint8_t(khmer_machine::SyllableType::BrokenCluster),
                              OT_DOTTEDCIRCLE, std::optional<uint8_t>(OT_Repha), std::nullopt)
            .value_or(false)) {
        ret = true;
    }

    const KhmerShapePlan& khmer_plan = plan.data_as<KhmerShapePlan>();

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        reorder_syllable_khmer(khmer_plan, start, end, buffer);
        start = end;
        end = buffer.next_syllable(start);
    }

    return ret;
}

} // namespace

/// Port of `|plan| Box::new(KhmerShapePlan::new(plan))`.
std::shared_ptr<void> khmer_create_data(const harfrust::ShapePlan& plan) {
    return std::make_shared<KhmerShapePlan>(make_khmer_plan(plan));
}

/// Port of `collect_features`.
void collect_features_khmer(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);

    // Do this before any lookups have been applied.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(setup_syllables_khmer));
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(reorder_khmer));

    // Testing suggests Uniscribe does NOT pause between basic features
    // (KhmerUI.ttf with U+1789,U+17BC / U+1789,U+17D2,U+1789 /
    // U+1789,U+17D2,U+1789,U+17BC).
    // https://github.com/harfbuzz/harfbuzz/issues/974
    planner.ot_map.enable_feature(indic_feature_tag("locl"),
                                  indic_feature_flags::F_PER_SYLLABLE, 1);
    planner.ot_map.enable_feature(indic_feature_tag("ccmp"),
                                  indic_feature_flags::F_PER_SYLLABLE, 1);

    for (size_t i = 0; i < 5; ++i) {
        planner.ot_map.add_feature(indic_feature_tag(KHMER_FEATURES[i].tag),
                                   KHMER_FEATURES[i].flags, 1);
    }

    // https://github.com/harfbuzz/harfbuzz/issues/3531
    // Don't need syllables anymore.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(syllabic_clear_var));

    for (size_t i = 5; i < KHMER_FEATURES.size(); ++i) {
        planner.ot_map.add_feature(indic_feature_tag(KHMER_FEATURES[i].tag),
                                   KHMER_FEATURES[i].flags, 1);
    }
}

/// Port of `override_features`.
void override_features_khmer(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);
    // The Khmer spec has 'clig' as a required shaping feature.
    planner.ot_map.enable_feature(tag_from_bytes('c', 'l', 'i', 'g'), feature_flags::F_NONE, 1);
    planner.ot_map.disable_feature(tag_from_bytes('l', 'i', 'g', 'a'));
}

namespace {

/// Port of `decompose`: five split matras have no Unicode decomposition.
std::optional<std::pair<uint32_t, uint32_t>> decompose_khmer(
    const normalize::NormalizeContext& ctx, uint32_t ab) {
    switch (ab) {
        case 0x17BE:
        case 0x17BF:
        case 0x17C0:
        case 0x17C4:
        case 0x17C5:
            return std::make_pair(0x17C1u, ab);
        default:
            return normalize::decompose_unicode(ctx, ab);
    }
}

/// Port of `compose`: keep split matras apart.
std::optional<uint32_t> compose_khmer(const normalize::NormalizeContext& /*ctx*/, uint32_t a,
                                      uint32_t b) {
    if (unicode::char_ext::general_category(a).is_mark()) return std::nullopt;
    return unicode::compose(a, b);
}

/// Port of `setup_masks`: record each glyph's Khmer category now; the masks need
/// the syllable structure, so they are set in `reorder_khmer`.
void setup_masks_khmer(const ShapePlan& /*plan*/, Buffer& buffer) {
    for (GlyphInfo& info : buffer.info_slice_mut()) {
        const auto [cat, pos] = indic_table::get_categories(info.glyph_id);
        (void)pos;
        info.set_khmer_category(cat);
    }
}

} // namespace

/// Port of `INDIC_SHAPER`'s Khmer sibling.
const OtShaper KHMER_SHAPER{
    .collect_features = collect_features_khmer,
    .override_features = override_features_khmer,
    .create_data = khmer_create_data,
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::ComposedDiacriticsNoShortCircuit,
    .decompose = decompose_khmer,
    .compose = compose_khmer,
    .setup_masks = setup_masks_khmer,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::None,
    .fallback_position = false,
};

} // namespace harfrust::ot
