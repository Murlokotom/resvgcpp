// Port of tiny-skia/src/path_geometry.rs

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include "lib.hpp"
#include "floating_point.hpp"
#include "../../tiny-skia-path/src/path_geometry.hpp"

namespace tiny_skia::path_geometry {

using tiny_skia_path::path_geometry::chop_cubic_at2;
using tiny_skia_path::path_geometry::chop_quad_at;
using tiny_skia_path::path_geometry::find_cubic_max_curvature;
using tiny_skia_path::path_geometry::find_unit_quad_roots;
using tiny_skia_path::path_geometry::CubicCoeff;
using tiny_skia_path::path_geometry::QuadCoeff;
using tiny_skia_path::NormalizedF32;
using tiny_skia_path::NormalizedF32Exclusive;

struct TValues {
    NormalizedF32Exclusive values[3] = {NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY()};
    size_t len_ = 0;
    bool is_empty() const { return len_ == 0; }
    size_t len() const { return len_; }
    NormalizedF32Exclusive& operator[](size_t i) { return values[i]; }
    const NormalizedF32Exclusive& operator[](size_t i) const { return values[i]; }
    NormalizedF32Exclusive* data() { return values; }
    const NormalizedF32Exclusive* data() const { return values; }
};

inline TValues new_t_values() { return TValues{}; }

size_t chop_quad_at_x_extrema(const Point src[3], Point dst[5]);
size_t chop_quad_at_y_extrema(const Point src[3], Point dst[5]);
size_t chop_cubic_at_x_extrema(const Point src[4], Point dst[10]);
size_t chop_cubic_at_y_extrema(const Point src[4], Point dst[10]);

void chop_cubic_at(const Point src[4], const NormalizedF32Exclusive* t_values, size_t t_len, Point* dst);
size_t chop_cubic_at_max_curvature(const Point src[4], NormalizedF32Exclusive t_values[3], Point* dst);

bool chop_mono_cubic_at_x(const Point src[4], float x, Point dst[7]);
bool chop_mono_cubic_at_y(const Point src[4], float y, Point dst[7]);

} // namespace tiny_skia::path_geometry
