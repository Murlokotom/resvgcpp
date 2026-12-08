// Port of harfrust-0.16.1/src/ot/shaper/indic.rs, part 1: the plan, the hooks
// that do not reorder, and the feature pipeline.
//
// The Indic shaper's feature list is a pipeline: `locl` and `ccmp` first, then
// the eleven "basic" features one at a time (each with a pause between them,
// because a font may depend on the order), then `final_reordering`, then the six
// "other" features applied together. The pauses are what let the shaper split
// the syllable into runs, find the base consonant, and reorder around it.
//
// Reordering itself is `indic_reorder.cpp`.

#include "ot/shaper/indic.hpp"

#include <array>
#include <cstdint>
#include <optional>

#include "budget.hpp"
#include "buffer.hpp"
#include "buffer_glyph.hpp"
#include "normalize.hpp"
#include "ot/data.hpp"
#include "ot/layout.hpp"
#include "ot/lookup/lookup.hpp"
#include "ot/lookup/would_apply.hpp"
#include "ot/map.hpp"
#include "ot/shaper/indic_machine.hpp"
#include "ot/shaper/indic_table.hpp"
#include "ot/shaper/mod.hpp"
#include "ot/shaper/syllabic.hpp"
#include "ot/shaper/vowel_constraints.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

namespace {

using feature_flags::F_GLOBAL;
using feature_flags::F_PER_SYLLABLE;

// `indic.hpp` spells the two joiner combinations out as numbers (it cannot
// include `ot/map.hpp`), so tie them back to the named constants here: a change
// in either place then fails to compile rather than silently changing which
// glyphs a feature covers.
static_assert(indic_feature_flags::F_MANUAL_JOINERS == feature_flags::F_MANUAL_JOINERS);
static_assert(indic_feature_flags::F_GLOBAL_MANUAL_JOINERS ==
              feature_flags::F_GLOBAL_MANUAL_JOINERS);

/// Port of `CONSONANT_FLAGS_INDIC`.
constexpr uint32_t CONSONANT_FLAGS_INDIC =
    category_flag(indic_category::OT_C) | category_flag(indic_category::OT_CS) |
    category_flag(indic_category::OT_Ra) | category_flag(indic_category::OT_CM) |
    category_flag(indic_category::OT_V) | category_flag(indic_category::OT_PLACEHOLDER) |
    category_flag(indic_category::OT_DOTTEDCIRCLE);

/// Port of `JOINER_FLAGS`.
constexpr uint32_t JOINER_FLAGS =
    category_flag(indic_category::OT_ZWJ) | category_flag(indic_category::OT_ZWNJ);

} // namespace

bool IndicWouldSubstituteFeature::would_substitute(const OtMap& map, const OtData& ot,
                                                   std::span<const uint32_t> glyphs,
                                                   int32_t* max_ops) const {
    WouldApplyContext ctx{glyphs, zero_context, max_ops};
    for (size_t i = lookup_begin; i < lookup_end; ++i) {
        const LookupMap& entry = map.lookup(LayoutTableKind::Gsub, i);
        const LayoutTable* table = ot.gsub();
        if (table == nullptr) continue;
        Budget budget = Budget::for_table_bytes(table->data().size());
        const auto cached = build_lookup(*table, entry.index, true, budget);
        if (cached.has_value() && lookup_would_apply(*cached, ctx)) return true;
    }
    return false;
}

IndicWouldSubstituteFeature IndicWouldSubstituteFeature::new_(const OtMap& map, Tag tag,
                                                             bool zero_context) {
    IndicWouldSubstituteFeature out;
    out.zero_context = zero_context;
    if (const auto stage = map.get_feature_stage(LayoutTableKind::Gsub, tag);
        stage.has_value()) {
        const auto range = map.stage_lookup_range(LayoutTableKind::Gsub, *stage);
        out.lookup_begin = range.first;
        out.lookup_end = range.second;
    }
    return out;
}

/// Port of `GlyphInfo::is_one_of`: false for a ligated glyph, whatever its
/// category, because ligation makes the original category meaningless.
bool indic_is_one_of(const GlyphInfo& info, uint32_t flags) {
    if (info.ligated()) return false;
    return (rb_flag_unsafe(info.get_indic_category()) & flags) != 0;
}

bool indic_is_joiner(const GlyphInfo& info) { return indic_is_one_of(info, JOINER_FLAGS); }

bool indic_is_consonant(const GlyphInfo& info) {
    return indic_is_one_of(info, CONSONANT_FLAGS_INDIC);
}

bool indic_is_halant(const GlyphInfo& info) {
    return indic_is_one_of(info, category_flag(indic_category::OT_H));
}

/// Port of `set_indic_properties`.
void set_indic_properties(GlyphInfo& info) {
    const uint32_t u = info.glyph_id;
    const auto [cat, pos] = indic_table::get_categories(u);
    info.set_indic_category(cat);
    info.set_indic_position(pos);
}

namespace {

IndicShapePlan make_indic_plan(const ShapePlan& plan) {
    IndicShapePlan out;

    // `INDIC_CONFIGS.iter().skip(1).find(|c| c.script == script)`, else entry 0.
    out.config = INDIC_CONFIGS[0];
    for (size_t i = 1; i < INDIC_CONFIGS.size(); ++i) {
        if (INDIC_CONFIGS[i].script.has_value() && plan.script.has_value() &&
            INDIC_CONFIGS[i].script->value.value == plan.script->value.value) {
            out.config = INDIC_CONFIGS[i];
            break;
        }
    }

    // Old-spec unless the GSUB script tag ends in '2'.
    const auto chosen = plan.ot_map.chosen_script(LayoutTableKind::Gsub);
    out.is_old_spec =
        out.config.has_old_spec &&
        (!chosen.has_value() || uint8_t(chosen->value & 0xFF) != uint8_t('2'));

    // Zero-context matching for the new spec of the main Indic scripts and the
    // one-spec scripts, but not the old spec. The Malayalam exception is
    // HarfBuzz's: testing showed old and new Malayalam both allow context while
    // new Bengali does not. Do not change this heuristic.
    const bool zero_context =
        !out.is_old_spec && !(plan.script.has_value() && *plan.script == Script::MALAYALAM);

    for (size_t i = 0; i < INDIC_FEATURES.size(); ++i) {
        out.mask_array[i] = (INDIC_FEATURES[i].flags & F_GLOBAL) != 0
                                ? 0
                                : plan.ot_map.get_1_mask(indic_feature_tag(INDIC_FEATURES[i].tag));
    }

    out.rphf = IndicWouldSubstituteFeature::new_(plan.ot_map, Tag::from_bytes("rphf"),
                                                zero_context);
    out.pref = IndicWouldSubstituteFeature::new_(plan.ot_map, Tag::from_bytes("pref"),
                                                zero_context);
    out.blwf = IndicWouldSubstituteFeature::new_(plan.ot_map, Tag::from_bytes("blwf"),
                                                zero_context);
    out.pstf = IndicWouldSubstituteFeature::new_(plan.ot_map, Tag::from_bytes("pstf"),
                                                zero_context);
    out.vatu = IndicWouldSubstituteFeature::new_(plan.ot_map, Tag::from_bytes("vatu"),
                                                zero_context);
    return out;
}

} // namespace

std::shared_ptr<void> indic_create_data(const ShapePlan& plan) {
    return std::make_shared<IndicShapePlan>(make_indic_plan(plan));
}

/// Port of `collect_features`.
void collect_features_indic(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);

    // Do this before any lookups have been applied.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(setup_syllables_indic));

    planner.ot_map.enable_feature(Tag::from_bytes("locl"), F_PER_SYLLABLE, 1);
    // The Indic specs do not require ccmp, but we apply it here since if there
    // is a use of it, it's typically at the beginning.
    planner.ot_map.enable_feature(Tag::from_bytes("ccmp"), F_PER_SYLLABLE, 1);

    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(initial_reordering_indic));

    for (size_t i = 0; i < 11; ++i) {
        planner.ot_map.add_feature(indic_feature_tag(INDIC_FEATURES[i].tag),
                                   INDIC_FEATURES[i].flags, 1);
        planner.ot_map.add_gsub_pause(nullptr);
    }

    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(final_reordering_indic));

    for (size_t i = 11; i < INDIC_FEATURES.size(); ++i) {
        planner.ot_map.add_feature(indic_feature_tag(INDIC_FEATURES[i].tag),
                                   INDIC_FEATURES[i].flags, 1);
    }
}

/// Port of `override_features`.
void override_features_indic(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);
    planner.ot_map.disable_feature(Tag::from_bytes("liga"));
    // Don't need syllables anymore.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(syllabic_clear_var));
}

/// Port of `preprocess_text`.
bool preprocess_text_indic(const ShapePlan& /*plan*/, const ShaperFont& /*font*/,
                           Buffer& buffer) {
    preprocess_text_vowel_constraints(buffer);
    return true;
}

/// Port of `decompose`: five letters must not be decomposed, because their
/// decomposed forms shape differently in the fonts the rule exists for.
std::optional<std::pair<uint32_t, uint32_t>> decompose_indic(
    const normalize::NormalizeContext& ctx, uint32_t ab) {
    switch (ab) {
        case 0x0931:  // DEVANAGARI LETTER RRA
        // https://github.com/harfbuzz/harfbuzz/issues/779
        case 0x09DC:  // BENGALI LETTER RRA
        case 0x09DD:  // BENGALI LETTER RHA
        case 0x0B94:  // TAMIL LETTER AU
            return std::nullopt;
        default:
            break;
    }
    return normalize::decompose_unicode(ctx, ab);
}

/// Port of `compose`: keep split matras apart, and recompose the two
/// composition exclusions the shaper needs.
std::optional<uint32_t> compose_indic(const normalize::NormalizeContext& /*ctx*/, uint32_t a,
                                      uint32_t b) {
    // Avoid recomposing split matras.
    if (unicode::char_ext::general_category(a).is_mark()) return std::nullopt;

    // Composition-exclusion exceptions that we want to recompose.
    if (a == 0x09AF && b == 0x09BC) return 0x09DF;

    return unicode::compose(a, b);
}

/// Port of `setup_masks`: the category and position variables are allocated,
/// and every glyph takes its Indic properties from the `packtab` table. No
/// feature masks are set here: they depend on the base consonant, which is only
/// known after `initial_reordering`.
void setup_masks_indic(const ShapePlan& /*plan*/, Buffer& buffer) {
    for (GlyphInfo& info : buffer.info_slice_mut()) set_indic_properties(info);
}

/// Port of `setup_syllables`.
std::optional<bool> setup_syllables_indic(const ShapePlan& /*plan*/, const ShaperFont& /*font*/,
                                          Buffer& buffer) {
    find_syllables_indic(buffer);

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

} // namespace harfrust::ot
