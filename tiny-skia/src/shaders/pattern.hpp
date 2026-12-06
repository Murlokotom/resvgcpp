// Port of tiny-skia/src/shaders/pattern.rs

#pragma once

#include "color.hpp"
#include "blend_mode.hpp"
#include "pixmap.hpp"
#include "transform.hpp"
#include "floating_point.hpp"
#include "shaders/mod.hpp"

namespace tiny_skia {
struct RasterPipelineBuilder;
}

namespace tiny_skia {

enum class FilterQuality {
    Nearest,
    Bilinear,
    Bicubic,
};

struct PixmapPaint {
    float opacity = 1.0f;
    BlendMode blend_mode = BlendMode::SourceOver;
    FilterQuality quality = FilterQuality::Nearest;
};

struct Pattern {
    PixmapRef pixmap{};
    FilterQuality quality = FilterQuality::Nearest;
    SpreadMode spread_mode = SpreadMode::Pad;
    tiny_skia_path::NormalizedF32 opacity = tiny_skia_path::NormalizedF32::ONE;
    Transform transform = Transform::identity();

    static struct Shader new_(PixmapRef pixmap, SpreadMode spread_mode, FilterQuality quality, float opacity, Transform transform);
    bool push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const;
};

} // namespace tiny_skia
