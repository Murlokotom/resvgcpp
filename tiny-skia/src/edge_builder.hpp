// Port of tiny-skia/src/edge_builder.rs
#pragma once

#include <vector>
#include <optional>
#include "lib.hpp"
#include "edge.hpp"
#include "geom.hpp"

namespace tiny_skia {

enum class Combine { No, Partial, Total };

struct ShiftedIntRect {
    ScreenIntRect shifted_;
    int32_t shift = 0;

    static std::optional<ShiftedIntRect> new_(const ScreenIntRect& rect, int32_t shift);
    const ScreenIntRect& shifted() const { return shifted_; }
    ScreenIntRect recover() const;
};

enum class PathEdgeKind { LineTo, QuadTo, CubicTo };

struct PathEdge {
    PathEdgeKind kind;
    Point p0, p1, p2, p3; // p2/p3 unused for line, p3 unused for quad

    static PathEdge LineTo(Point a, Point b) { return {PathEdgeKind::LineTo, a,b,{},{} }; }
    static PathEdge QuadTo(Point a, Point b, Point c) { return {PathEdgeKind::QuadTo, a,b,c,{} }; }
    static PathEdge CubicTo(Point a, Point b, Point c, Point d) { return {PathEdgeKind::CubicTo, a,b,c,d}; }
};

struct PathEdgeIter {
    const Path* path = nullptr;
    size_t verb_index = 0;
    size_t points_index = 0;
    Point move_to = Point::zero();
    bool needs_close_line = false;

    std::optional<PathEdge> next();
    std::optional<PathEdge> close_line();
};

PathEdgeIter edge_iter(const Path& path);

struct BasicEdgeBuilder {
    std::vector<Edge> edges;
    int32_t clip_shift = 0;

    explicit BasicEdgeBuilder(int32_t clip_shift);
    static std::optional<std::vector<Edge>> build_edges(const Path& path, const ShiftedIntRect* clip, int32_t clip_shift);
    bool build(const Path& path, const ShiftedIntRect* clip, bool can_cull_to_the_right);
    void push_line(const Point points[2]);
    void push_quad(const Point* points); // expects 3
    void push_cubic(const Point* points); // expects 4
};

} // namespace tiny_skia
