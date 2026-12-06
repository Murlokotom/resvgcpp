// Port of tiny-skia/src/edge.rs

#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <cassert>
#include "lib.hpp"
#include "fixed_point.hpp"
#include "math.hpp"
#include "geom.hpp"

namespace tiny_skia {

struct LineEdge;
struct QuadraticEdge;
struct CubicEdge;

struct LineEdge {
    std::optional<uint32_t> next;
    std::optional<uint32_t> prev;
    FDot16 x = 0;
    FDot16 dx = 0;
    int32_t first_y = 0;
    int32_t last_y = 0;
    int8_t winding = 0;

    LineEdge() = default;

    static std::optional<LineEdge> new_(Point p0, Point p1, int32_t shift);

    bool intersects_clip(const ScreenIntRect& clip) const;
    bool update(FDot16 x0, FDot16 y0, FDot16 x1, FDot16 y1);
    void chop_line_with_clip(const ScreenIntRect& clip);
    bool is_vertical() const { return dx == 0; }

    int32_t x_at_y(int32_t y) const;
};

struct QuadraticEdge {
    LineEdge line{};
    int8_t curve_count = 0;
    uint8_t curve_shift = 0;
    FDot16 qx = 0;
    FDot16 qy = 0;
    FDot16 qdx = 0;
    FDot16 qdy = 0;
    FDot16 q_last_x = 0;
    FDot16 q_last_y = 0;
    FDot16 qddx = 0;
    FDot16 qddy = 0;

    static std::optional<QuadraticEdge> new_(const Point points[3], int32_t shift);
    bool update();
};

struct CubicEdge {
    LineEdge line{};
    int8_t curve_count = 0;
    uint8_t curve_shift = 0;
    uint8_t dshift = 0;
    FDot16 cx = 0;
    FDot16 cy = 0;
    FDot16 cdx = 0;
    FDot16 cdy = 0;
    FDot16 cddx = 0;
    FDot16 cddy = 0;
    FDot16 cdddx = 0;
    FDot16 cdddy = 0;
    FDot16 c_last_x = 0;
    FDot16 c_last_y = 0;

    static std::optional<CubicEdge> new_(const Point points[4], int32_t shift);
    static std::optional<CubicEdge> new2(const Point points[4], int32_t shift, bool sort_y);
    bool update();
};

struct Edge {
    std::variant<LineEdge, QuadraticEdge, CubicEdge> v;

    Edge() : v(LineEdge{}) {}
    Edge(LineEdge l) : v(l) {}
    Edge(QuadraticEdge q) : v(std::move(q)) {}
    Edge(CubicEdge c) : v(std::move(c)) {}

    LineEdge& as_line();
    const LineEdge& as_line() const;

    LineEdge* as_line_mut() { return &as_line(); }

    bool is_line() const { return std::holds_alternative<LineEdge>(v); }
    bool is_quadratic() const { return std::holds_alternative<QuadraticEdge>(v); }
    bool is_cubic() const { return std::holds_alternative<CubicEdge>(v); }
};

} // namespace tiny_skia
