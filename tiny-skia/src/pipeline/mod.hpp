// Port of tiny-skia/src/pipeline/mod.rs

#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <array>
#include <optional>
#include "color.hpp"
#include "geom.hpp"
#include "pixmap.hpp"
#include "floating_point.hpp"
#include "wide/mod.hpp"
#include "transform.hpp"
#include "pipeline/stage.hpp"
#include "shaders/mod.hpp"
#include "pipeline/contexts.hpp"

#include "pipeline/highp.hpp"
#include "pipeline/lowp.hpp"

namespace tiny_skia::pipeline {

struct RasterPipeline;

struct RasterPipelineBuilder {
    std::vector<Stage> stages;
    bool force_hq_pipeline = false;
    Context ctx{};

    RasterPipelineBuilder() = default;
    void set_force_hq_pipeline(bool hq) { force_hq_pipeline = hq; }
    void push(Stage stage) { stages.push_back(stage); }
    void push_transform(const Transform& ts) {
        if (ts.is_finite() && !ts.is_identity()) { stages.push_back(Stage::Transform); ctx.transform = ts; }
    }
    void push_uniform_color(PremultipliedColor c);
    RasterPipeline compile();
};

struct RasterPipeline {
    enum class Kind { High, Low } kind = Kind::High;
    std::vector<highp::StageFn> functions;
    std::vector<highp::StageFn> tail_functions;
    std::vector<lowp::StageFn> low_functions;
    std::vector<lowp::StageFn> low_tail_functions;
    Context ctx{};

    void run(const ScreenIntRect& rect, AAMaskCtx aa_mask_ctx, MaskCtx mask_ctx,
             PixmapRef pixmap_src, SubPixmapMut* pixmap_dst);
};

} // namespace tiny_skia::pipeline
