#include "pipeline/blitter.hpp"
#include "painter.hpp"
#include "alpha_runs.hpp"
#include "math.hpp"
#include "blend_mode.hpp"
#include "shaders/mod.hpp"
#include "shaders/pattern.hpp"

namespace tiny_skia::pipeline {

static MaskCtx mask_ctx_from(const std::optional<SubMaskRef>& mask) {
    if (mask) return {mask->data, mask->real_width};
    return {};
}

std::optional<RasterPipelineBlitter> RasterPipelineBlitter::new_(const Paint& paint, std::optional<SubMaskRef> mask, SubPixmapMut* pixmap) {
    if (!pixmap) return std::nullopt;

    if (mask) {
        if (mask->size.width() != pixmap->size.width() || mask->size.height() != pixmap->size.height()) {
            return std::nullopt;
        }
    }

    switch (paint.blend_mode) {
        case BlendMode::Destination:
            return std::nullopt;
        case BlendMode::DestinationIn:
            if (paint.shader.is_opaque() && paint.is_solid_color()) return std::nullopt;
            break;
        default:
            break;
    }

    BlendMode blend_mode = paint.blend_mode;
    if (paint.shader.is_opaque() && blend_mode == BlendMode::SourceOver && !mask.has_value()) {
        blend_mode = BlendMode::Source;
    }

    std::optional<PremultipliedColorU8> memset2d_color;
    if (paint.is_solid_color() && blend_mode == BlendMode::Source && !mask.has_value()) {
        if (paint.shader.kind == Shader::Kind::SolidColor) {
            memset2d_color = paint.shader.solid_color.premultiply().to_color_u8();
        }
    }

    if (blend_mode == BlendMode::Clear && !paint.anti_alias && !mask.has_value()) {
        blend_mode = BlendMode::Source;
        memset2d_color = PremultipliedColorU8::TRANSPARENT;
    }

    RasterPipeline blit_anti_h_rp;
    {
        RasterPipelineBuilder p;
        p.set_force_hq_pipeline(paint.force_hq_pipeline);
        if (!paint.shader.push_stages(paint.colorspace, p)) return std::nullopt;
        if (mask.has_value()) p.push(Stage::MaskU8);

        if (BlendMode_should_pre_scale_coverage(blend_mode)) {
            p.push(Stage::Scale1Float);
            p.push(Stage::LoadDestination);
            if (auto s = ColorSpace_expand_dest_stage(paint.colorspace)) p.push(*s);
            if (auto s = BlendMode_to_stage(blend_mode)) p.push(*s);
        } else {
            p.push(Stage::LoadDestination);
            if (auto s = ColorSpace_expand_dest_stage(paint.colorspace)) p.push(*s);
            if (auto s = BlendMode_to_stage(blend_mode)) p.push(*s);
            p.push(Stage::Lerp1Float);
        }

        if (auto s = ColorSpace_compress_stage(paint.colorspace)) p.push(*s);
        p.push(Stage::Store);
        blit_anti_h_rp = p.compile();
    }

    RasterPipeline blit_rect_rp;
    {
        RasterPipelineBuilder p;
        p.set_force_hq_pipeline(paint.force_hq_pipeline);
        if (!paint.shader.push_stages(paint.colorspace, p)) return std::nullopt;
        if (mask.has_value()) p.push(Stage::MaskU8);

        if (blend_mode == BlendMode::SourceOver && !mask.has_value()) {
            if (auto s = ColorSpace_compress_stage(paint.colorspace)) p.push(*s);
            p.push(Stage::SourceOverRgba);
        } else {
            if (blend_mode != BlendMode::Source) {
                p.push(Stage::LoadDestination);
                if (auto bs = BlendMode_to_stage(blend_mode)) {
                    if (auto s = ColorSpace_expand_dest_stage(paint.colorspace)) p.push(*s);
                    p.push(*bs);
                }
            }
            if (auto s = ColorSpace_compress_stage(paint.colorspace)) p.push(*s);
            p.push(Stage::Store);
        }
        blit_rect_rp = p.compile();
    }

    RasterPipeline blit_mask_rp;
    {
        RasterPipelineBuilder p;
        p.set_force_hq_pipeline(paint.force_hq_pipeline);
        if (!paint.shader.push_stages(paint.colorspace, p)) return std::nullopt;
        if (mask.has_value()) p.push(Stage::MaskU8);

        if (BlendMode_should_pre_scale_coverage(blend_mode)) {
            p.push(Stage::ScaleU8);
            p.push(Stage::LoadDestination);
            if (auto s = ColorSpace_expand_dest_stage(paint.colorspace)) p.push(*s);
            if (auto s = BlendMode_to_stage(blend_mode)) p.push(*s);
        } else {
            p.push(Stage::LoadDestination);
            if (auto s = ColorSpace_expand_dest_stage(paint.colorspace)) p.push(*s);
            if (auto s = BlendMode_to_stage(blend_mode)) p.push(*s);
            p.push(Stage::LerpU8);
        }
        if (auto s = ColorSpace_compress_stage(paint.colorspace)) p.push(*s);
        p.push(Stage::Store);
        blit_mask_rp = p.compile();
    }

    PixmapRef pixmap_src{};
    if (paint.shader.kind == Shader::Kind::Pattern && paint.shader.pattern) {
        pixmap_src = paint.shader.pattern->pixmap;
    } else {
        static const uint8_t dummy[4] = {0,0,0,0};
        auto d = PixmapRef::from_bytes(dummy, 4, 1, 1);
        if (d) pixmap_src = *d;
    }

    RasterPipelineBlitter b;
    b.mask = mask;
    b.pixmap_src = pixmap_src;
    b.pixmap = pixmap;
    b.memset2d_color = memset2d_color;
    b.blit_anti_h_rp = std::move(blit_anti_h_rp);
    b.blit_rect_rp = std::move(blit_rect_rp);
    b.blit_mask_rp = std::move(blit_mask_rp);
    b.is_mask = false;
    return b;
}

std::optional<RasterPipelineBlitter> RasterPipelineBlitter::new_mask(SubPixmapMut* pixmap) {
    if (!pixmap) return std::nullopt;
    auto color = Color::WHITE.premultiply();

    RasterPipeline blit_anti_h_rp;
    { RasterPipelineBuilder p; p.push_uniform_color(color); p.push(Stage::LoadDestinationU8); p.push(Stage::Lerp1Float); p.push(Stage::StoreU8); blit_anti_h_rp = p.compile(); }
    RasterPipeline blit_rect_rp;
    { RasterPipelineBuilder p; p.push_uniform_color(color); p.push(Stage::StoreU8); blit_rect_rp = p.compile(); }
    RasterPipeline blit_mask_rp;
    { RasterPipelineBuilder p; p.push_uniform_color(color); p.push(Stage::LoadDestinationU8); p.push(Stage::LerpU8); p.push(Stage::StoreU8); blit_mask_rp = p.compile(); }

    static const uint8_t dummy[4] = {0,0,0,0};
    auto d = PixmapRef::from_bytes(dummy, 4, 1, 1);
    RasterPipelineBlitter b;
    b.mask = std::nullopt;
    if (d) b.pixmap_src = *d;
    b.pixmap = pixmap;
    b.memset2d_color = color.to_color_u8();
    b.blit_anti_h_rp = std::move(blit_anti_h_rp);
    b.blit_rect_rp = std::move(blit_rect_rp);
    b.blit_mask_rp = std::move(blit_mask_rp);
    b.is_mask = true;
    return b;
}

void RasterPipelineBlitter::blit_h(uint32_t x, uint32_t y, LengthU32 width) {
    auto r = ScreenIntRect::from_xywh_safe(x, y, width, LENGTH_U32_ONE);
    blit_rect(r);
}

void RasterPipelineBlitter::blit_anti_h(uint32_t x, uint32_t y, AlphaU8* antialias, AlphaRun* runs) {
    auto mctx = mask_ctx_from(mask);
    size_t aa_offset = 0;
    size_t run_offset = 0;
    auto run_opt = runs[0];
    while (run_opt.has_value()) {
        uint16_t run = *run_opt;
        auto width_opt = LengthU32::new_(static_cast<uint32_t>(run));
        if (!width_opt) { run_offset += run; aa_offset += run; run_opt = runs[run_offset]; continue; }
        auto width = *width_opt;

        if (antialias[aa_offset] == ALPHA_U8_TRANSPARENT) {
        } else if (antialias[aa_offset] == ALPHA_U8_OPAQUE) {
            blit_h(x, y, width);
        } else {
            blit_anti_h_rp.ctx.current_coverage = static_cast<float>(antialias[aa_offset]) * (1.0f / 255.0f);
            auto rect = ScreenIntRect::from_xywh_safe(x, y, width, LENGTH_U32_ONE);
            blit_anti_h_rp.run(rect, AAMaskCtx{}, mctx, pixmap_src, pixmap);
        }

        x += width.get();
        run_offset += static_cast<size_t>(run);
        aa_offset += static_cast<size_t>(run);
        run_opt = runs[run_offset];
    }
}

void RasterPipelineBlitter::blit_v(uint32_t x, uint32_t y, LengthU32 height, AlphaU8 alpha) {
    auto bounds = ScreenIntRect::from_xywh_safe(x, y, LENGTH_U32_ONE, height);

    BlitterMask mask;
    mask.image[0] = alpha;
    mask.image[1] = alpha;
    mask.bounds = bounds;
    mask.row_bytes = 0; // so we reuse the 1 "row" for all of height

    blit_mask(mask, bounds);
}

void RasterPipelineBlitter::blit_anti_h2(uint32_t x, uint32_t y, AlphaU8 alpha0, AlphaU8 alpha1) {
    auto bounds = ScreenIntRect::from_xywh_safe(x, y, LengthU32::new_(2).value(), LENGTH_U32_ONE);

    BlitterMask mask;
    mask.image[0] = alpha0;
    mask.image[1] = alpha1;
    mask.bounds = bounds;
    mask.row_bytes = 2;

    blit_mask(mask, bounds);
}

void RasterPipelineBlitter::blit_anti_v2(uint32_t x, uint32_t y, AlphaU8 alpha0, AlphaU8 alpha1) {
    auto bounds = ScreenIntRect::from_xywh_safe(x, y, LENGTH_U32_ONE, LengthU32::new_(2).value());

    BlitterMask mask;
    mask.image[0] = alpha0;
    mask.image[1] = alpha1;
    mask.bounds = bounds;
    mask.row_bytes = 1;

    blit_mask(mask, bounds);
}

void RasterPipelineBlitter::blit_rect(const ScreenIntRect& rect) {
    auto mctx = mask_ctx_from(mask);

    if (memset2d_color) {
        PremultipliedColorU8 c = *memset2d_color;
        if (is_mask) {
            uint8_t* data = pixmap->data;
            for (uint32_t y = 0; y < rect.height(); ++y) {
                size_t start = pixmap->offset(static_cast<size_t>(rect.x()), static_cast<size_t>(rect.y() + y));
                size_t end = start + static_cast<size_t>(rect.width());
                for (size_t i = start; i < end; ++i) {
                    data[i] = c.alpha();
                }
            }
        } else {
            PremultipliedColorU8* pixels = pixmap->pixels_mut();
            for (uint32_t y = 0; y < rect.height(); ++y) {
                size_t start = pixmap->offset(static_cast<size_t>(rect.x()), static_cast<size_t>(rect.y() + y));
                size_t end = start + static_cast<size_t>(rect.width());
                for (size_t i = start; i < end; ++i) {
                    pixels[i] = c;
                }
            }
        }

        return;
    }

    blit_rect_rp.run(rect, AAMaskCtx{}, mctx, pixmap_src, pixmap);
}

void RasterPipelineBlitter::blit_mask(const BlitterMask& mask, const ScreenIntRect& clip) {
    pipeline::AAMaskCtx aa_mask_ctx;
    aa_mask_ctx.pixels[0] = mask.image[0];
    aa_mask_ctx.pixels[1] = mask.image[1];
    aa_mask_ctx.stride = mask.row_bytes;
    aa_mask_ctx.shift = static_cast<size_t>(mask.bounds.left() + mask.bounds.top() * mask.row_bytes);

    auto mask_ctx = mask_ctx_from(this->mask);

    blit_mask_rp.run(clip, aa_mask_ctx, mask_ctx, pixmap_src, pixmap);
}

} // namespace tiny_skia::pipeline

