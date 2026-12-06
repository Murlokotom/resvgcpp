#include "pipeline/mod.hpp"

namespace tiny_skia::pipeline {

void RasterPipelineBuilder::push_uniform_color(PremultipliedColor c) {
    float r = c.red(), g = c.green(), b = c.blue(), a = c.alpha();
    UniformColorCtx uc;
    uc.r = r; uc.g = g; uc.b = b; uc.a = a;
    uc.rgba = {
        static_cast<uint16_t>(r * 255.0f + 0.5f),
        static_cast<uint16_t>(g * 255.0f + 0.5f),
        static_cast<uint16_t>(b * 255.0f + 0.5f),
        static_cast<uint16_t>(a * 255.0f + 0.5f),
    };
    stages.push_back(Stage::UniformColor);
    ctx.uniform_color = uc;
}

RasterPipeline RasterPipelineBuilder::compile() {
    RasterPipeline p;
    p.ctx = ctx;
    if (stages.empty()) {
        p.kind = RasterPipeline::Kind::High;
        p.functions = {};
        p.tail_functions = {};
        return p;
    }

    bool is_lowp_compatible = true;
    for (auto s : stages) {
        size_t idx = static_cast<size_t>(s);
        if (idx >= STAGES_COUNT) { is_lowp_compatible = false; break; }
        if (lowp::fn_ptr_eq(lowp::STAGES[idx], lowp::null_fn)) { is_lowp_compatible = false; break; }
    }

    if (force_hq_pipeline || !is_lowp_compatible) {
        p.kind = RasterPipeline::Kind::High;
        p.functions.clear();
        p.tail_functions.clear();
        for (auto s : stages) {
            size_t idx = static_cast<size_t>(s);
            p.functions.push_back(idx < STAGES_COUNT ? highp::STAGES[idx] : highp::just_return);
        }
        p.functions.push_back(highp::just_return);
        p.tail_functions = p.functions;
        for (auto& fn : p.tail_functions) {
            if (highp::fn_ptr_eq(fn, highp::load_dst)) fn = highp::load_dst_tail;
            else if (highp::fn_ptr_eq(fn, highp::store)) fn = highp::store_tail;
            else if (highp::fn_ptr_eq(fn, highp::load_dst_u8)) fn = highp::load_dst_u8_tail;
            else if (highp::fn_ptr_eq(fn, highp::store_u8)) fn = highp::store_u8_tail;
            else if (highp::fn_ptr_eq(fn, highp::source_over_rgba)) fn = highp::source_over_rgba_tail;
        }
    } else {
        p.kind = RasterPipeline::Kind::Low;
        p.low_functions.clear();
        p.low_tail_functions.clear();
        for (auto s : stages) {
            size_t idx = static_cast<size_t>(s);
            p.low_functions.push_back(idx < STAGES_COUNT ? lowp::STAGES[idx] : lowp::just_return);
        }
        p.low_functions.push_back(lowp::just_return);
        p.low_tail_functions = p.low_functions;
        for (auto& fn : p.low_tail_functions) {
            if (lowp::fn_ptr_eq(fn, lowp::load_dst)) fn = lowp::load_dst_tail;
            else if (lowp::fn_ptr_eq(fn, lowp::store)) fn = lowp::store_tail;
            else if (lowp::fn_ptr_eq(fn, lowp::load_dst_u8)) fn = lowp::load_dst_u8_tail;
            else if (lowp::fn_ptr_eq(fn, lowp::store_u8)) fn = lowp::store_u8_tail;
            else if (lowp::fn_ptr_eq(fn, lowp::source_over_rgba)) fn = lowp::source_over_rgba_tail;
        }
    }
    return p;
}

void RasterPipeline::run(const ScreenIntRect& rect, AAMaskCtx aa_mask_ctx, MaskCtx mask_ctx,
                         PixmapRef pixmap_src, SubPixmapMut* pixmap_dst) {
    if (kind == Kind::High) {
        highp::start(functions.data(), tail_functions.data(), &rect, aa_mask_ctx, mask_ctx, &ctx, pixmap_src, pixmap_dst);
    } else {
        lowp::start(low_functions.data(), low_tail_functions.data(), &rect, aa_mask_ctx, mask_ctx, &ctx, pixmap_dst);
    }
}

} // namespace tiny_skia::pipeline

