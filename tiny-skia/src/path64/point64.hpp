// Port of tiny-skia/src/path64/point64.rs

#pragma once
#include <cstdint>
#include "lib.hpp"

namespace tiny_skia::path64 {

enum class SearchAxis { X, Y };

struct Point64 {
    double x = 0.0;
    double y = 0.0;

    Point64() = default;
    Point64(double x_, double y_) : x(x_), y(y_) {}

    static Point64 from_xy(double x, double y) { return Point64{x, y}; }
    static Point64 from_point(Point p) { return Point64{static_cast<double>(p.x), static_cast<double>(p.y)}; }
    static Point64 zero() { return Point64{0.0, 0.0}; }
    Point to_point() const { return Point::from_xy(static_cast<float>(x), static_cast<float>(y)); }
    double axis_coord(SearchAxis axis) const { return axis == SearchAxis::X ? x : y; }
    bool operator==(const Point64&) const = default;
};

} // namespace tiny_skia::path64
