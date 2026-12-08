// Port of harfrust-0.16.1/src/shape.rs
//
// `shape()` is the whole pipeline in one place: Unicode properties, cluster
// formation, native direction, the shaper's preprocessing, GSUB, GPOS, and then
// the post passes that hide ignorables, deal with variation selectors and
// propagate the cluster flags. Each step is a named function called in the order
// HarfBuzz calls it, because the order is the behaviour: a mask set after
// normalisation would miss the glyphs normalisation created, and flag
// propagation has to be last or a later pass could change a cluster.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "buffer.hpp"
#include "feature.hpp"
#include "plan.hpp"
#include "script.hpp"
#include "shaper_font.hpp"

namespace harfrust {

/// Port of `ShapeError`.
enum class ShapeError : uint8_t {
    None = 0,
    /// The buffer already holds glyphs.
    AlreadyShaped,
    /// No direction was set and none could be guessed.
    DirectionUnset,
    /// The plan's direction does not match the buffer's.
    DirectionMismatch,
    /// The plan's script does not match the buffer's.
    ScriptMismatch,
};

/// Port of `ShapeOptions`.
struct ShapeOptions {
    /// A prebuilt plan, or null to build one from the buffer's properties.
    const ShapePlan* plan = nullptr;
    const std::vector<Feature>* features = nullptr;
    std::optional<float> point_size;

    /// Port of `ShapeOptions::new`.
    static ShapeOptions new_() { return ShapeOptions{}; }
    /// Port of `ShapeOptions::plan`.
    ShapeOptions& set_plan(const ShapePlan* p) {
        plan = p;
        return *this;
    }
    /// Port of `ShapeOptions::features`.
    ShapeOptions& set_features(const std::vector<Feature>* f) {
        features = f;
        return *this;
    }
};

/// Port of `shape`.
[[nodiscard]] ShapeError shape(const ShaperFont& font, Buffer& buffer,
                               const ShapeOptions& options);

} // namespace harfrust
