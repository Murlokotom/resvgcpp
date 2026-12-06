// Port of tiny-skia/src/shaders/gradient.rs

#pragma once

#include <vector>
#include <functional>

#include "color.hpp"
#include "transform.hpp"
#include "shaders/mod.hpp"
#include "pipeline/contexts.hpp"

namespace tiny_skia {

namespace pipeline { struct RasterPipelineBuilder; }

// The default SCALAR_NEARLY_ZERO threshold of .0024 is too big and causes regressions
// for svg gradients defined in the wild.
inline constexpr float DEGENERATE_THRESHOLD = 1.0f / static_cast<float>(1 << 15);

/// A gradient point.
struct GradientStop {
    tiny_skia_path::NormalizedF32 position;
    Color color;

    /// `position` will be clamped to a 0..=1 range.
    static GradientStop new_(float position, Color color);
};

struct Gradient {
    std::vector<GradientStop> stops;
    SpreadMode tile_mode = SpreadMode::Pad;
    Transform transform = Transform::identity();
    Transform points_to_unit = Transform::identity();
    bool colors_are_opaque = false;
    bool has_uniform_stops = false;

    static Gradient new_(std::vector<GradientStop> stops, SpreadMode tile_mode,
                         Transform transform, Transform points_to_unit);
    bool push_stages(pipeline::RasterPipelineBuilder& p, ColorSpace cs,
                     const std::function<void(pipeline::RasterPipelineBuilder&)>& push_stages_pre,
                     const std::function<void(pipeline::RasterPipelineBuilder&)>& push_stages_post) const;
    void apply_opacity(float opacity);
};

} // namespace tiny_skia
