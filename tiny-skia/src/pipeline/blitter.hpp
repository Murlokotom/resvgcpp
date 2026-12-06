// Port of tiny-skia/src/pipeline/blitter.rs

#pragma once

#include <optional>
#include "../blitter.hpp"
#include "alpha_runs.hpp"
#include "color.hpp"
#include "geom.hpp"
#include "mask.hpp"
#include "pixmap.hpp"
#include "pipeline/mod.hpp"

namespace tiny_skia {
struct Paint;
}

namespace tiny_skia::pipeline {

struct RasterPipelineBlitter final : Blitter {
    std::optional<SubMaskRef> mask;
    PixmapRef pixmap_src{};
    SubPixmapMut* pixmap = nullptr;
    std::optional<PremultipliedColorU8> memset2d_color;
    RasterPipeline blit_anti_h_rp;
    RasterPipeline blit_rect_rp;
    RasterPipeline blit_mask_rp;
    bool is_mask = false;

    static std::optional<RasterPipelineBlitter> new_(const Paint& paint, std::optional<SubMaskRef> mask, SubPixmapMut* pixmap);
    static std::optional<RasterPipelineBlitter> new_mask(SubPixmapMut* pixmap);

    void blit_h(uint32_t x, uint32_t y, LengthU32 width) override;
    void blit_anti_h(uint32_t x, uint32_t y, AlphaU8* antialias, AlphaRun* runs) override;
    void blit_v(uint32_t x, uint32_t y, LengthU32 height, AlphaU8 alpha) override;
    void blit_anti_h2(uint32_t x, uint32_t y, AlphaU8 alpha0, AlphaU8 alpha1) override;
    void blit_anti_v2(uint32_t x, uint32_t y, AlphaU8 alpha0, AlphaU8 alpha1) override;
    void blit_rect(const ScreenIntRect& rect) override;
    void blit_mask(const BlitterMask& mask, const ScreenIntRect& clip) override;
};

} // namespace tiny_skia::pipeline
