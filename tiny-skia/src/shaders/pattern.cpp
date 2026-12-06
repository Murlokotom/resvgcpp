#include "shaders/pattern.hpp"
#include "pipeline/mod.hpp"
#include <cmath>

namespace tiny_skia {

Shader Pattern::new_(PixmapRef pixmap, SpreadMode spread_mode, FilterQuality quality, float opacity, Transform transform) {
    auto p = std::make_shared<Pattern>();
    p->pixmap = pixmap;
    p->spread_mode = spread_mode;
    p->quality = quality;
    p->opacity = tiny_skia_path::NormalizedF32::new_clamped(opacity);
    p->transform = transform;
    return Shader::PatternShader(p);
}

bool Pattern::push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& b) const {
    auto inv = transform.invert();
    if (!inv) return false;
    auto ts = *inv;

    b.push(pipeline::Stage::SeedShader);
    b.push_transform(ts);

    FilterQuality q = quality;
    if (ts.is_identity() || ts.is_translate()) q = FilterQuality::Nearest;
    if (q == FilterQuality::Bilinear && ts.is_translate()) {
        if (ts.tx == std::trunc(ts.tx) && ts.ty == std::trunc(ts.ty)) q = FilterQuality::Nearest;
    }

    switch (q) {
        case FilterQuality::Nearest: {
            b.ctx.limit_x = pipeline::TileCtx{static_cast<float>(pixmap.width()), pixmap.width() ? 1.0f / pixmap.width() : 0.0f};
            b.ctx.limit_y = pipeline::TileCtx{static_cast<float>(pixmap.height()), pixmap.height() ? 1.0f / pixmap.height() : 0.0f};
            if (spread_mode == SpreadMode::Repeat) b.push(pipeline::Stage::Repeat);
            else if (spread_mode == SpreadMode::Reflect) b.push(pipeline::Stage::Reflect);
            b.push(pipeline::Stage::Gather);
            break;
        }
        case FilterQuality::Bilinear: {
            b.ctx.sampler = pipeline::SamplerCtx{spread_mode,
                pixmap.width() ? 1.0f / pixmap.width() : 0.0f,
                pixmap.height() ? 1.0f / pixmap.height() : 0.0f};
            b.push(pipeline::Stage::Bilinear);
            break;
        }
        case FilterQuality::Bicubic: {
            b.ctx.sampler = pipeline::SamplerCtx{spread_mode,
                pixmap.width() ? 1.0f / pixmap.width() : 0.0f,
                pixmap.height() ? 1.0f / pixmap.height() : 0.0f};
            b.push(pipeline::Stage::Bicubic);
            b.push(pipeline::Stage::Clamp0);
            b.push(pipeline::Stage::ClampA);
            break;
        }
    }

    if (opacity.get() != 1.0f) {
        b.ctx.current_coverage = opacity.get();
        b.push(pipeline::Stage::Scale1Float);
    }

    if (auto stage = ColorSpace_expand_stage(cs)) b.push(*stage);
    return true;
}

} // namespace tiny_skia
