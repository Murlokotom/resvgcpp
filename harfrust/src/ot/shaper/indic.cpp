// Port of harfrust-0.16.1/src/ot/shaper/indic.rs, part 1: the plan and the
// feature set.
//
// The Indic shaper's feature list is a pipeline: `locl` and `ccmp` first, then
// the eleven "basic" features one at a time (each with a pause between them,
// because a font may depend on the order), then `final_reordering`, then the six
// "other" features applied together. The pauses are what let the shaper
// reorganise the syllable between them.

#include "ot/shaper/indic.hpp"

#include <cstdint>

#include "buffer_glyph.hpp"
#include "budget.hpp"
#include "ot/data.hpp"
#include "ot/layout.hpp"
#include "ot/map.hpp"
#include "ot/shaper/indic_machine.hpp"
#include "ot/lookup/lookup.hpp"
#include "ot/lookup/would_apply.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust::ot {

namespace {

using feature_flags::F_GLOBAL;
using feature_flags::F_GLOBAL_MANUAL_JOINERS;
using feature_flags::F_MANUAL_JOINERS;
using feature_flags::F_PER_SYLLABLE;

/// Port of `feature_flags` for the INDIC_FEATURES table, which is declared with
/// zero flags in `indic.hpp` (the header cannot include `ot/map.hpp` without a
/// cycle). The order matches the array.
constexpr std::array<uint32_t, 17> INDIC_FEATURE_FLAGS = {
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // nukt
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // akhn
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // rphf
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // rkrf
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // pref
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // blwf
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // abvf
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // half
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // pstf
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // vatu
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // cjct
    F_MANUAL_JOINERS | F_PER_SYLLABLE,         // init
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // pres
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // abvs
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // blws
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // psts
    F_GLOBAL_MANUAL_JOINERS | F_PER_SYLLABLE,  // haln
};

} // namespace

/// Port of `IndicWouldSubstituteFeature`.
struct IndicWouldSubstituteFeature {
    /// The GSUB lookups of the feature's stage, as indices into the map's list.
    size_t lookup_begin = 0;
    size_t lookup_end = 0;
    bool zero_context = false;

    /// Port of `IndicWouldSubstituteFeature::new`.
    static IndicWouldSubstituteFeature new_(const OtMap& map, Tag tag, bool zero_context) {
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

    /// Port of `would_substitute`: draws on `*max_ops`, and nothing substitutes
    /// once they are spent.
    [[nodiscard]] bool would_substitute(const OtMap& map, const OtData& ot,
                                        std::span<const uint32_t> glyphs,
                                        int32_t* max_ops) const {
        WouldApplyContext ctx{glyphs, zero_context, max_ops};
        for (size_t i = lookup_begin; i < lookup_end; ++i) {
            const LookupMap& entry = map.lookup(LayoutTableKind::Gsub, i);
            // The map's entry names a lookup index in the table; the port builds
            // a `CachedLookup` per application, so ask the table directly.
            const LayoutTable* table = ot.gsub();
            if (table == nullptr) continue;
            Budget budget = Budget::for_table_bytes(table->data().size());
            const auto cached = build_lookup(*table, entry.index, true, budget);
            if (cached.has_value() && lookup_would_apply(*cached, ctx)) return true;
        }
        return false;
    }
};

/// Port of `IndicShapePlan`.
struct IndicShapePlan {
    IndicConfig config;
    bool is_old_spec = false;
    IndicWouldSubstituteFeature rphf;
    IndicWouldSubstituteFeature pref;
    IndicWouldSubstituteFeature blwf;
    IndicWouldSubstituteFeature pstf;
    IndicWouldSubstituteFeature vatu;
    std::array<Mask, 17> mask_array{};

    /// Port of `IndicShapePlan::new`.
    static IndicShapePlan new_(const ShapePlan& plan);
};

IndicShapePlan IndicShapePlan::new_(const ShapePlan& plan) {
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

    const auto chosen = plan.ot_map.chosen_script(LayoutTableKind::Gsub);
    out.is_old_spec =
        out.config.has_old_spec &&
        (!chosen.has_value() || (chosen->value & 0xFF) != uint32_t('2'));

    // Zero-context matching for the new spec of the main Indic scripts and the
    // one-spec scripts, but not the old spec. The Malayalam exception is
    // HarfBuzz's: testing showed old and new Malayalam both allow context while
    // new Bengali does not. Do not change this heuristic.
    const bool zero_context =
        !out.is_old_spec && !(plan.script.has_value() && *plan.script == Script::MALAYALAM);

    for (size_t i = 0; i < INDIC_FEATURES.size(); ++i) {
        out.mask_array[i] = (INDIC_FEATURE_FLAGS[i] & F_GLOBAL) != 0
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

/// Port of `collect_features`.
void collect_features_indic(ShapePlanner& planner) {
    // Before any lookup applies.
    planner.ot_map.add_gsub_pause(nullptr);  // setup_syllables, wired in indic.cpp

    planner.ot_map.enable_feature(Tag::from_bytes("locl"), F_PER_SYLLABLE, 1);
    // The Indic specs do not require ccmp, but a font that uses it does so at
    // the start.
    planner.ot_map.enable_feature(Tag::from_bytes("ccmp"), F_PER_SYLLABLE, 1);

    planner.ot_map.add_gsub_pause(nullptr);  // initial_reordering

    for (size_t i = 0; i < 11; ++i) {
        planner.ot_map.add_feature(indic_feature_tag(INDIC_FEATURES[i].tag),
                                   INDIC_FEATURE_FLAGS[i], 1);
        planner.ot_map.add_gsub_pause(nullptr);
    }

    planner.ot_map.add_gsub_pause(nullptr);  // final_reordering

    for (size_t i = 11; i < INDIC_FEATURES.size(); ++i) {
        planner.ot_map.add_feature(indic_feature_tag(INDIC_FEATURES[i].tag),
                                   INDIC_FEATURE_FLAGS[i], 1);
    }
}

/// Port of `override_features`.
void override_features_indic(ShapePlanner& planner) {
    planner.ot_map.disable_feature(Tag::from_bytes("liga"));
    planner.ot_map.add_gsub_pause(nullptr);  // syllabic_clear_var
}

} // namespace harfrust::ot
