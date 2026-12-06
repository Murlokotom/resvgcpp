// Port of tiny-skia/src/shaders/linear_gradient.rs

#pragma once

#include <vector>
#include <optional>

#include "shaders/mod.hpp"
#include "shaders/gradient.hpp"

namespace tiny_skia {

namespace pipeline { struct RasterPipelineBuilder; }

/// A linear gradient shader.
struct LinearGradient {
    Gradient base;

    /// Creates a new linear gradient shader.
    ///
    /// Returns `Shader::SolidColor` when:
    /// - `stops.len()` == 1
    /// - `start` and `end` are very close
    ///
    /// Returns `None` when:
    /// - `stops` is empty
    /// - `start` == `end`
    /// - `transform` is not invertible
    static std::optional<Shader> new_(Point start, Point end, std::vector<GradientStop> stops,
                                      SpreadMode mode, Transform transform);

    bool is_opaque() const { return base.colors_are_opaque; }
    bool push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const;
};

} // namespace tiny_skia
