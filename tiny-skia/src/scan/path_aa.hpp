// Port of tiny-skia/src/scan/path_aa.rs

#pragma once

#include "lib.hpp"
#include "geom.hpp"
#include "blitter.hpp"
#include "painter.hpp"

namespace tiny_skia { struct Path; }

namespace tiny_skia::scan::path_aa {

void fill_path(const Path& path, FillRule fill_rule, const ScreenIntRect& clip, Blitter* blitter);

} // namespace tiny_skia::scan::path_aa
