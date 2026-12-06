// Port of tiny-skia/src/scan/hairline.rs

#pragma once

#include "lib.hpp"
#include "geom.hpp"
#include "blitter.hpp"

namespace tiny_skia { struct Path; enum class LineCap; }

namespace tiny_skia::scan::hairline {

using LineProc = void(*)(const Point* pts, size_t count, const ScreenIntRect* clip, Blitter* blitter);

void stroke_path(const Path& path, LineCap line_cap, const ScreenIntRect& clip, Blitter* blitter);

void stroke_path_impl(const Path& path, LineCap line_cap, const ScreenIntRect& clip,
                      LineProc line_proc, Blitter* blitter);

} // namespace tiny_skia::scan::hairline
