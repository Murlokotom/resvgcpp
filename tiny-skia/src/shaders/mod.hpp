// Port of tiny-skia/src/shaders/mod.rs

#pragma once

#include <variant>
#include <cstdint>
#include <memory>
#include <optional>
#include "color.hpp"
#include "transform.hpp"

namespace tiny_skia {

namespace pipeline { struct RasterPipelineBuilder; }

/// A shader spreading mode.
enum class SpreadMode {
    Pad,
    Reflect,
    Repeat,
};

// `pub use linear_gradient::LinearGradient;` etc. - the real definitions live in
// the per-file headers; `shaders/mod.hpp` only needs them as forward declarations
// because `Shader` stores them behind `std::shared_ptr`.
struct LinearGradient;
struct RadialGradient;
struct SweepGradient;
struct Pattern;

enum class FilterQuality;

struct Shader {
    enum class Kind { SolidColor, LinearGradient, RadialGradient, SweepGradient, Pattern } kind = Kind::SolidColor;
    Color solid_color = Color::BLACK;
    std::shared_ptr<Pattern> pattern;
    std::shared_ptr<LinearGradient> linear_gradient;
    std::shared_ptr<RadialGradient> radial_gradient;
    std::shared_ptr<SweepGradient> sweep_gradient;

    static Shader SolidColor(Color c) { Shader s; s.kind = Kind::SolidColor; s.solid_color = c; return s; }
    static Shader PatternShader(std::shared_ptr<Pattern> p) { Shader s; s.kind = Kind::Pattern; s.pattern = std::move(p); return s; }
    static Shader LinearGradientShader(std::shared_ptr<LinearGradient> g) { Shader s; s.kind = Kind::LinearGradient; s.linear_gradient = std::move(g); return s; }
    static Shader RadialGradientShader(std::shared_ptr<RadialGradient> g) { Shader s; s.kind = Kind::RadialGradient; s.radial_gradient = std::move(g); return s; }
    static Shader SweepGradientShader(std::shared_ptr<SweepGradient> g) { Shader s; s.kind = Kind::SweepGradient; s.sweep_gradient = std::move(g); return s; }

    bool is_opaque() const;
    bool push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const;
    void transform(const Transform& ts);
    void apply_opacity(float opacity);
};

} // namespace tiny_skia
