// Port of harfrust-0.16.1/src/planner.rs
//
// The planner turns segment properties into a `ShapePlan`: it picks the shaper,
// lets it add and override features, then decides, from what the font actually
// offers, who does substitution and who does positioning — GSUB/GPOS, AAT, or
// the fallback passes.
//
// The port has no AAT parser and no `trak` reader, so every branch that would
// need them is false without the tables, and the plan says so by never enabling
// them. `apply_morx`, `apply_kerx`, `apply_kern` and `apply_trak` therefore stay
// false, which is exactly what `categorize` does for a font without the tables.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "feature.hpp"
#include "language.hpp"
#include "ot/map.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "script.hpp"
#include "shaper_font.hpp"

namespace harfrust {

/// Port of `ShapePlanner`.
struct ShapePlanner {
    LayoutData layout;
    Direction direction = Direction::Invalid;
    std::optional<Script> script;
    std::optional<Language> language;
    /// Port of `ot_map`, which is `OtMapBuilder` upstream.
    ot::OtMapBuilder ot_map;
    bool apply_morx = false;
    bool script_zero_marks = true;
    bool script_fallback_position = true;
    const ot::OtShaper* shaper = nullptr;

    /// Port of `ShapePlanner::new`.
    ShapePlanner(const LayoutData& layout_, Direction direction_, std::optional<Script> script_,
                 const Language* language_);

    /// Port of `collect_features`.
    void collect_features(const std::vector<Feature>& user_features);

    /// Port of `compile`.
    [[nodiscard]] ShapePlan compile(const std::vector<Feature>& features);
};

} // namespace harfrust
