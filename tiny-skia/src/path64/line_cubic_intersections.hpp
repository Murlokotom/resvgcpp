// Port of tiny-skia/src/path64/line_cubic_intersections.rs

#pragma once
#include "cubic64.hpp"

namespace tiny_skia::path64::line_cubic_intersections {

size_t horizontal_intersect(const cubic64::Cubic64& cubic, double axis_intercept, double roots[3]);
size_t vertical_intersect(const cubic64::Cubic64& cubic, double axis_intercept, double roots[3]);

} // namespace tiny_skia::path64::line_cubic_intersections
