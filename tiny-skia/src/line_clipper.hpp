// Port of tiny-skia/src/line_clipper.rs

#pragma once

#include <cstddef>
#include <span>
#include "lib.hpp"

namespace tiny_skia::line_clipper {

inline constexpr size_t MAX_POINTS = 4;

std::span<const Point> clip(const Point src[2], const Rect& clip_rect, bool can_cull_to_the_right, Point points[MAX_POINTS]);
bool intersect(const Point src[2], const Rect& clip_rect, Point dst[2]);

} // namespace tiny_skia::line_clipper
