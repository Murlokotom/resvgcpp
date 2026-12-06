// Port of tiny-skia/src/path64/cubic64.rs

#pragma once
#include <array>
#include <cstddef>
#include "point64.hpp"
#include "mod.hpp"

namespace tiny_skia::path64::cubic64 {

inline constexpr size_t POINT_COUNT = 4;

struct Cubic64Pair {
    Point64 points[7]{};
};

struct Cubic64 {
    Point64 points[POINT_COUNT]{};

    Cubic64() = default;
    explicit Cubic64(Point64 pts[POINT_COUNT]) { for (size_t i=0;i<POINT_COUNT;++i) points[i]=pts[i]; }

    std::array<double, POINT_COUNT * 2> as_f64_slice() const;
    Point64 point_at_t(double t) const;
    size_t search_roots(size_t extrema, double axis_intercept, SearchAxis x_axis, double extreme_ts[6], double* valid_roots) const;
    size_t find_inflections(double* t_values) const;
    double binary_search(double min, double max, double axis_intercept, SearchAxis x_axis) const;
    Cubic64Pair chop_at(double t) const;
};

struct Coefficients { double a,b,c,d; };
Coefficients coefficients(const double* src);
size_t roots_valid_t(double a, double b, double c, double d, double t[3]);
size_t find_extrema(const double* src, double* t_values);

} // namespace tiny_skia::path64::cubic64
