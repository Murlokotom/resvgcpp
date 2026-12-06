// Port of tiny-skia/src/shaders/radial_gradient.rs

#pragma once

#include <vector>
#include <optional>

#include "shaders/mod.hpp"
#include "shaders/gradient.hpp"

namespace tiny_skia {

namespace pipeline { struct RasterPipelineBuilder; }

struct FocalData {
    float r1 = 0.0f;      // r1 after mapping focal point to (0, 0)
    float focal_x = 0.0f; // f
    bool is_swapped = false;

    bool set(float r0, float r1, Transform& matrix);
    bool is_focal_on_circle() const;
    bool is_well_behaved() const;
    bool is_natively_focal() const;
};

/// Rust `enum GradientType { Radial { .. }, Strip { .. }, Focal(FocalData) }`.
///
/// C++ deviation: payload enums are modelled as a `Kind` tag plus one field per
/// variant, mirroring the convention already used for `imagesize::ImageType`.
struct GradientType {
    enum class Kind { Radial, Strip, Focal } kind = Kind::Radial;
    // Rust: GradientType::Radial { radius1, radius2 }
    float radius1 = 0.0f;
    float radius2 = 0.0f;
    // Rust: GradientType::Strip { scaled_r0 }
    /// Radius of the first circle scaled by the distance between centers (r0 / d_center)
    float scaled_r0 = 0.0f;
    // Rust: GradientType::Focal(FocalData)
    FocalData focal{};
};

/// A 2-point conical gradient shader.
struct RadialGradient {
    Gradient base;
    GradientType gradient_type;

    /// Creates a new two-point conical gradient shader.
    ///
    /// Returns `Shader::SolidColor` when `stops.len()` == 1.
    /// Returns `None` when `stops` is empty, a radius is negative, `transform` is not
    /// invertible, or the gradient is degenerate (except specific pad-mode cases).
    static std::optional<Shader> new_(Point start_point, float start_radius, Point end_point,
                                      float end_radius, std::vector<GradientStop> stops,
                                      SpreadMode mode, Transform transform);

    /// Creates a simple radial gradient shader without validation.
    static std::optional<Shader> new_radial_unchecked(Point center, float radius,
                                                      std::vector<GradientStop> stops,
                                                      SpreadMode mode, Transform transform);

    bool is_opaque() const { return base.colors_are_opaque; }
    bool push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const;
};

} // namespace tiny_skia
