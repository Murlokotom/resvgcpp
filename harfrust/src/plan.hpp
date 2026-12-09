// Port of harfrust-0.16.1/src/plan.rs
//
// A `ShapePlan` is everything about shaping that does not depend on the text:
// the direction, script and language, the shaper chosen for them, the feature
// map, and the flags the shaping passes branch on. It is built once (by
// `planner.rs`) and reused for every run with the same properties.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "direction.hpp"
#include "feature.hpp"
#include "language.hpp"
#include "aat/map.hpp"
#include "ot/map.hpp"
#include "ot/shaper/mod.hpp"
#include "script.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust {

/// Port of `ShapePlan`.
struct ShapePlan {
    Direction direction = Direction::Invalid;
    std::optional<Script> script;
    std::optional<Language> language;
    const ot::OtShaper* shaper = nullptr;
    ot::OtMap ot_map;
    /// Port of `ShapePlan::aat_map`: the compiled AAT chain flags. Empty unless
    /// `apply_morx` is set, which is what the no-user-features path reads.
    aat::AatMap aat_map;

    // Port of the four masks and `requested_kerning`/`has_frac`/`has_vert`:
    // the fraction and vertical machinery.
    ot::Mask frac_mask = 0;
    ot::Mask numr_mask = 0;
    ot::Mask dnom_mask = 0;
    ot::Mask rtlm_mask = 0;
    ot::Mask kern_mask = 0;

    bool requested_kerning = false;
    bool has_frac = false;
    bool has_vert = false;
    bool has_gpos_mark = false;
    bool zero_marks = false;
    bool fallback_glyph_classes = false;
    bool fallback_mark_positioning = false;
    bool adjust_mark_positioning_when_zeroing = false;

    bool apply_gpos = false;
    bool apply_fallback_kern = false;
    bool apply_kern = false;
    bool apply_kerx = false;
    bool apply_morx = false;
    bool apply_trak = false;

    /// Port of `user_features`, kept so a plan can be matched against a key.
    std::vector<Feature> user_features;

    /// Port of `ShapePlan::data`: the shaper's own plan data.
    ///
    /// Rust uses `Box<dyn Any>`; the port stores a `shared_ptr<void>` plus a
    /// type tag, since only one shaper's data is alive per plan and the accessor
    /// knows the type it asks for.
    std::shared_ptr<void> data;
    const void* data_type = nullptr;

    /// Port of `ShapePlan::data::<T>()`.
    template <typename T>
    [[nodiscard]] const T& data_as() const {
        return *static_cast<const T*>(data.get());
    }
};

/// Port of `ShapePlanKey`: what makes two plans interchangeable.
///
/// Rust also folds in the font's variations (feature variations and lookup
/// coordinates). The port has no variable fonts in its corpus and no variation
/// reader for the layout tables, so those two fields are absent; a font with
/// them is out of scope and documented in `MODULES.md`.
struct ShapePlanKey {
    std::optional<Script> script;
    Direction direction = Direction::Invalid;
    std::optional<Language> language;
    std::vector<Feature> features;

    /// Port of `ShapePlanKey::matches`.
    [[nodiscard]] bool matches(const ShapePlan& plan) const;
};

} // namespace harfrust
