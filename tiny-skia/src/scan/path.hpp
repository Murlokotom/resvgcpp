// Port of tiny-skia/src/scan/path.rs

#pragma once

#include "lib.hpp"
#include "geom.hpp"
#include "blitter.hpp"
#include "painter.hpp"

namespace tiny_skia { struct Path; }

namespace tiny_skia::scan::path {

void fill_path(const Path& path, FillRule fill_rule, const ScreenIntRect& clip, Blitter* blitter);

void fill_path_impl(const Path& path, FillRule fill_rule, const ScreenIntRect& clip_rect,
                    int32_t start_y, int32_t stop_y, int32_t shift_edges_up,
                    bool path_contained_in_clip, Blitter* blitter);

} // namespace tiny_skia::scan::path
