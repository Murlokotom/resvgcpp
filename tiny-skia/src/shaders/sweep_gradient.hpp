// Port of tiny-skia/src/shaders/sweep_gradient.rs

#pragma once

#include <vector>
#include <optional>

#include "shaders/mod.hpp"
#include "shaders/gradient.hpp"

namespace tiny_skia {

namespace pipeline { struct RasterPipelineBuilder; }

/// A radial gradient.
struct SweepGradient {
    Gradient base;
    float t0 = 0.0f;
    float t1 = 0.0f;

    /// Creates a new 2-point conical gradient shader.
    static std::optional<Shader> new_(Point center, float start_angle, float end_angle,
                                      std::vector<GradientStop> stops, SpreadMode mode,
                                      Transform transform);

    bool is_opaque() const { return base.colors_are_opaque; }
    bool push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const;
};

} // namespace tiny_skia
