// Port of tiny-skia/src/scan/hairline_aa.rs

#pragma once

#include "lib.hpp"
#include "geom.hpp"
#include "blitter.hpp"

namespace tiny_skia { struct Path; enum class LineCap; }

namespace tiny_skia::scan::hairline_aa {

void fill_rect(const Rect& rect, const ScreenIntRect& clip, Blitter* blitter);
void stroke_path(const Path& path, LineCap line_cap, const ScreenIntRect& clip, Blitter* blitter);

} // namespace tiny_skia::scan::hairline_aa
