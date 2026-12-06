// Port of tiny-skia/src/painter.rs (partial)

#pragma once

#include "shaders/mod.hpp"
#include "blend_mode.hpp"
#include "color.hpp"

namespace tiny_skia {

enum class FillRule {
    Winding,
    EvenOdd,
};

struct Paint {
    Shader shader = Shader::SolidColor(Color::BLACK);
    BlendMode blend_mode = BlendMode::SourceOver;
    bool anti_alias = true;
    ColorSpace colorspace = ColorSpace::Linear;
    bool force_hq_pipeline = false;

    Paint() = default;

    void set_color(Color color) { shader = Shader::SolidColor(color); }
    void set_color_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { set_color(Color::from_rgba8(r, g, b, a)); }
    bool is_solid_color() const { return shader.kind == Shader::Kind::SolidColor; }
};

} // namespace tiny_skia
