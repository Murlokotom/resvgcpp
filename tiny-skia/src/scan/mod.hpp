// Port of tiny-skia/src/scan/mod.rs

#pragma once

#include "lib.hpp"
#include "geom.hpp"
#include "blitter.hpp"

namespace tiny_skia { struct Path; enum class FillRule; }

namespace tiny_skia::scan {

void fill_rect(const Rect& rect, const ScreenIntRect& clip, Blitter* blitter);
void fill_rect_aa(const Rect& rect, const ScreenIntRect& clip, Blitter* blitter);

} // namespace tiny_skia::scan
