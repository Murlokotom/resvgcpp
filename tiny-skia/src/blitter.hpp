// Port of tiny-skia/src/blitter.rs

#pragma once

#include <cstdint>
#include "geom.hpp"
#include "alpha_runs.hpp"
#include "color.hpp"
#include "lib.hpp"

namespace tiny_skia {

struct BlitterMask {
    uint8_t image[2] = {0, 0};
    ScreenIntRect bounds;
    uint32_t row_bytes = 0;
};

struct Blitter {
    virtual ~Blitter() = default;
    virtual void blit_h(uint32_t /*x*/, uint32_t /*y*/, LengthU32 /*width*/) {}
    virtual void blit_anti_h(uint32_t /*x*/, uint32_t /*y*/, AlphaU8* /*antialias*/, AlphaRun* /*runs*/) {}
    virtual void blit_v(uint32_t /*x*/, uint32_t /*y*/, LengthU32 /*height*/, AlphaU8 /*alpha*/) {}
    virtual void blit_anti_h2(uint32_t /*x*/, uint32_t /*y*/, AlphaU8 /*alpha0*/, AlphaU8 /*alpha1*/) {}
    virtual void blit_anti_v2(uint32_t /*x*/, uint32_t /*y*/, AlphaU8 /*alpha0*/, AlphaU8 /*alpha1*/) {}
    virtual void blit_rect(const ScreenIntRect& /*rect*/) {}
    virtual void blit_mask(const BlitterMask& /*mask*/, const ScreenIntRect& /*clip*/) {}
};

} // namespace tiny_skia
