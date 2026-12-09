// Port of harfrust-0.16.1/src/planner.rs

#include "planner.hpp"

#include "aat/morx.hpp"

#include <algorithm>

#include <array>

#include "ot/data.hpp"
#include "ot/mod.hpp"
#include "tag.hpp"

namespace harfrust {

namespace {

using ot::feature_flags::F_GLOBAL;
using ot::feature_flags::F_GLOBAL_HAS_FALLBACK;
using ot::feature_flags::F_GLOBAL_MANUAL_JOINERS;
using ot::feature_flags::F_GLOBAL_SEARCH;
using ot::feature_flags::F_HAS_FALLBACK;
using ot::feature_flags::F_MANUAL_JOINERS;
using ot::feature_flags::F_NONE;
using ot::feature_flags::F_RANDOM;

/// Port of `COMMON_FEATURES`.
constexpr std::array<std::pair<Tag, uint32_t>, 7> COMMON_FEATURES = {{
    {Tag::from_bytes("abvm"), F_GLOBAL},
    {Tag::from_bytes("blwm"), F_GLOBAL},
    {Tag::from_bytes("ccmp"), F_GLOBAL},
    {Tag::from_bytes("locl"), F_GLOBAL},
    {Tag::from_bytes("mark"), F_GLOBAL_MANUAL_JOINERS},
    {Tag::from_bytes("mkmk"), F_GLOBAL_MANUAL_JOINERS},
    {Tag::from_bytes("rlig"), F_GLOBAL},
}};

/// Port of `HORIZONTAL_FEATURES`.
constexpr std::array<std::pair<Tag, uint32_t>, 7> HORIZONTAL_FEATURES = {{
    {Tag::from_bytes("calt"), F_GLOBAL},
    {Tag::from_bytes("clig"), F_GLOBAL},
    {Tag::from_bytes("curs"), F_GLOBAL},
    {Tag::from_bytes("dist"), F_GLOBAL},
    {Tag::from_bytes("kern"), F_GLOBAL_HAS_FALLBACK},
    {Tag::from_bytes("liga"), F_GLOBAL},
    {Tag::from_bytes("rclt"), F_GLOBAL},
}};

} // namespace

ShapePlanner::ShapePlanner(const LayoutData& layout_, Direction direction_,
                           std::optional<Script> script_, const Language* language_)
    : layout(layout_),
      direction(direction_),
      script(script_),
      language(language_ != nullptr ? std::optional<Language>(*language_) : std::nullopt),
      ot_map(layout_, script_, language_) {
    std::optional<Tag> gsub_script;
    if (const auto chosen = ot_map.chosen_script(ot::LayoutTableKind::Gsub);
        chosen.has_value()) {
        gsub_script = Tag(chosen->value);
    }
    shaper = script.has_value() ? &ot::categorize(*script_, direction_, gsub_script)
                                : &ot::DEFAULT_SHAPER;

    script_zero_marks = shaper->zero_width_marks != ot::ZeroWidthMarks::None;
    script_fallback_position = shaper->fallback_position;

    // Port of the morx decision: `morx || mort`, and either the run is
    // horizontal or there is no GSUB to do the work instead.
    const bool has_morx_or_mort =
        layout_.aat != nullptr && (layout_.aat->morx().has_value() ||
                                   layout_.aat->mort().has_value());
    apply_morx = has_morx_or_mort &&
                 (is_horizontal(direction_) || layout_.ot == nullptr ||
                  layout_.ot->gsub() == nullptr);
    // Port of HarfBuzz issue 1528 would swap in `DUMBER_SHAPER` here - a shaper
    // with no `collect_features`/`override_features` hooks - so a scripted
    // shaper does not ask for features the AAT machine already handled. The port
    // has no `DUMBER_SHAPER` clone; the effect is that a scripted shaper's extra
    // feature requests still reach the AAT map, which can enable chains the
    // reference would not. Recorded rather than silently dropped.
}

void ShapePlanner::collect_features(const std::vector<Feature>& user_features) {
    ot_map.is_simple = true;

    ot_map.enable_feature(Tag::from_bytes("rvrn"), F_NONE, 1);
    ot_map.add_gsub_pause(nullptr);

    switch (direction) {
        case Direction::LeftToRight:
            ot_map.enable_feature(Tag::from_bytes("ltra"), F_NONE, 1);
            ot_map.enable_feature(Tag::from_bytes("ltrm"), F_NONE, 1);
            break;
        case Direction::RightToLeft:
            ot_map.enable_feature(Tag::from_bytes("rtla"), F_NONE, 1);
            ot_map.add_feature(Tag::from_bytes("rtlm"), F_NONE, 1);
            break;
        default: break;
    }

    // Automatic fractions.
    ot_map.add_feature(Tag::from_bytes("frac"), F_NONE, 1);
    ot_map.add_feature(Tag::from_bytes("numr"), F_NONE, 1);
    ot_map.add_feature(Tag::from_bytes("dnom"), F_NONE, 1);

    // Random alternates.
    ot_map.enable_feature(Tag::from_bytes("rand"), F_RANDOM, ot::OT_MAP_MAX_VALUE);

    // Tracking. A dummy feature lets a caller disable an AAT `trak` table.
    ot_map.enable_feature(Tag::from_bytes("trak"), F_HAS_FALLBACK, 1);

    ot_map.enable_feature(Tag::from_bytes("Harf"), F_NONE, 1);  // considered required
    ot_map.enable_feature(Tag::from_bytes("HARF"), F_NONE, 1);  // considered discretionary

    if (shaper->collect_features != nullptr) {
        ot_map.is_simple = false;
        shaper->collect_features(this);
    }

    ot_map.enable_feature(Tag::from_bytes("Buzz"), F_NONE, 1);
    ot_map.enable_feature(Tag::from_bytes("BUZZ"), F_NONE, 1);

    for (const auto& [tag, flags] : COMMON_FEATURES) {
        ot_map.add_feature(tag, flags, 1);
    }

    if (is_horizontal(direction)) {
        for (const auto& [tag, flags] : HORIZONTAL_FEATURES) {
            ot_map.add_feature(tag, flags, 1);
        }
    } else {
        // Keep a fallback mask when vertical kerning is requested.
        ot_map.add_feature(Tag::from_bytes("vkrn"), F_GLOBAL_HAS_FALLBACK, 0);

        // Only `vert` is applied: it is searched for in the whole feature list,
        // whatever script or langsys lists it.
        ot_map.enable_feature(Tag::from_bytes("vert"), F_GLOBAL_SEARCH, 1);
    }

    if (!user_features.empty()) ot_map.is_simple = false;

    for (const Feature& feature : user_features) {
        const uint32_t flags = feature.is_global() ? F_GLOBAL : F_NONE;
        ot_map.add_feature(feature.tag, flags, feature.value);
    }

    if (shaper->override_features != nullptr) {
        shaper->override_features(this);
    }
}

ShapePlan ShapePlanner::compile(const std::vector<Feature>& features) {
    ShapePlan plan;
    plan.ot_map = ot_map.compile();

    plan.frac_mask = plan.ot_map.get_1_mask(Tag::from_bytes("frac"));
    plan.numr_mask = plan.ot_map.get_1_mask(Tag::from_bytes("numr"));
    plan.dnom_mask = plan.ot_map.get_1_mask(Tag::from_bytes("dnom"));
    plan.has_frac = plan.frac_mask != 0 || (plan.numr_mask != 0 && plan.dnom_mask != 0);

    plan.rtlm_mask = plan.ot_map.get_1_mask(Tag::from_bytes("rtlm"));
    plan.has_vert = plan.ot_map.get_1_mask(Tag::from_bytes("vert")) != 0;

    const bool horizontal = is_horizontal(direction);
    const Tag kern_tag = horizontal ? Tag::from_bytes("kern") : Tag::from_bytes("vkrn");
    plan.kern_mask = plan.ot_map.get_mask(kern_tag).first;
    plan.requested_kerning = plan.kern_mask != 0;

    const auto has_gpos_kern =
        plan.ot_map.get_feature_index(ot::LayoutTableKind::Gpos, kern_tag).has_value();
    const bool disable_gpos =
        shaper->gpos_tag.has_value() &&
        !(plan.ot_map.chosen_script(ot::LayoutTableKind::Gpos).has_value() &&
          plan.ot_map.chosen_script(ot::LayoutTableKind::Gpos)->value == shaper->gpos_tag->value);

    // Who provides glyph classes: GDEF or Unicode.
    const bool has_glyph_classes =
        layout.ot != nullptr && layout.ot->has_glyph_classes();
    plan.fallback_glyph_classes = !has_glyph_classes;

    // Who substitutes: GSUB, or the fallback. There is no morx.
    const bool apply_morx = this->apply_morx;

    // Who positions. There is no kerx or kern; those flags stay false.
    const bool has_gsub = !apply_morx && layout.ot != nullptr && layout.ot->gsub() != nullptr;
    const bool has_gpos = !disable_gpos && layout.ot != nullptr && layout.ot->gpos() != nullptr;
    bool apply_gpos = has_gpos;

    // Port of the `kern`/`kerx` decision: GPOS wins when both it and GSUB are
    // present, else `kerx`, else `kern`.
    const bool has_kerx = layout.aat != nullptr && layout.aat->kerx_table() != nullptr;
    bool apply_kerx = false;

    // Prefer GPOS over kerx when GSUB is present too; see upstream's comment.
    if (has_kerx && !(has_gsub && has_gpos)) {
        apply_kerx = true;
        apply_gpos = false;
    }

    const bool needs_kerning = !has_gpos_kern || !apply_gpos;
    if (needs_kerning && has_kerx) apply_kerx = true;

    const bool has_kern = layout.aat != nullptr && layout.aat->kern_table() != nullptr;
    // Port of `has_kerning(self.layout.aat)`: a `kern`/`kerx` table with at least
    // one subtable.
    const bool apply_kern = needs_kerning && !apply_kerx && has_kern && script_fallback_position;

    // Port of `let mut aat_map = AatMap::default(); if self.apply_morx {
    // self.aat_map.compile(self.layout.aat, &mut aat_map); }`.
    if (apply_morx && layout.aat != nullptr) {
        aat::AatMapBuilder builder(language);
        builder.compile(*layout.aat, plan.aat_map, [&](const aat::FeatureInfo&) {
            aat::compile_flags(*layout.aat, builder, plan.aat_map);
        });
    }

    plan.apply_gpos = apply_gpos;
    plan.apply_fallback_kern = !(apply_gpos || apply_kerx || apply_kern);
    plan.apply_kern = apply_kern;
    plan.apply_kerx = apply_kerx;
    plan.apply_morx = apply_morx;
    // Port of `let apply_trak = self.layout.apply_trak;`: `trak`+`STAT` present.
    plan.apply_trak = layout.apply_trak;

    // Port of `zero_marks`:
    //   script_zero_marks && (!apply_kerx || apply_gpos)
    //                      && (!apply_kern || !has_machine_kerning)
    // With no AAT there is no kerx and no kern, so both parenthesised terms are
    // true and the flag is the script's preference alone. Making it depend on
    // `apply_gpos` instead skipped mark zeroing in every font without GPOS, and
    // those fonts are exactly the ones the fallback positioner then moves by
    // hand — so the mark kept its advance *and* got the offset.
    // Port of `zero_marks`:
    //   script_zero_marks && (!apply_kerx || apply_gpos)
    //                      && (!apply_kern || !has_machine_kerning)
    //
    // The subtable list has to be materialised once: `subtables()` builds it on
    // every call, so `begin()` and `end()` from two calls would point into two
    // different temporaries.
    const std::vector<read_fonts::tables::kern::Subtable> kern_subtables =
        layout.aat != nullptr && layout.aat->kern().has_value()
            ? layout.aat->kern()->subtables()
            : std::vector<read_fonts::tables::kern::Subtable>{};
    const bool has_machine_kerning =
        std::any_of(kern_subtables.begin(), kern_subtables.end(),
                    [](const read_fonts::tables::kern::Subtable& s) { return s.format == 1; });
    plan.zero_marks = script_zero_marks && (!apply_kerx || apply_gpos) &&
                      (!apply_kern || !has_machine_kerning);
    plan.has_gpos_mark = apply_gpos && plan.ot_map.get_1_mask(Tag::from_bytes("mark")) != 0;

    const bool has_cross_kerning =
        std::any_of(kern_subtables.begin(), kern_subtables.end(),
                    [](const read_fonts::tables::kern::Subtable& s) {
                        return s.is_cross_stream();
                    });
    bool adjust_mark_positioning_when_zeroing =
        !apply_gpos && !apply_kerx && (!apply_kern || !has_cross_kerning);
    plan.fallback_mark_positioning =
        adjust_mark_positioning_when_zeroing && script_fallback_position;

    if (apply_morx) adjust_mark_positioning_when_zeroing = false;
    plan.adjust_mark_positioning_when_zeroing = adjust_mark_positioning_when_zeroing;

    plan.direction = direction;
    plan.script = script;
    plan.language = language;
    plan.shaper = shaper;
    plan.user_features = features;

    // Port of `if let Some(func) = self.shaper.create_data { plan.data = Some(func(&plan)) }`.
    if (shaper->create_data != nullptr) plan.data = shaper->create_data(plan);
    return plan;
}

} // namespace harfrust
