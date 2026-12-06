// Port of tiny-skia/src/edge_clipper.rs

#pragma once

#include <vector>
#include <optional>
#include "lib.hpp"
#include "edge_builder.hpp"

namespace tiny_skia {

inline constexpr size_t MAX_VERBS = 18;
using ClippedEdges = std::vector<PathEdge>;

struct EdgeClipper {
    Rect clip;
    bool can_cull_to_the_right = false;
    ClippedEdges edges;

    static EdgeClipper new_(Rect clip, bool can_cull_to_the_right);
    std::optional<ClippedEdges> clip_line(Point p0, Point p1);
    void push_line(Point p0, Point p1);
    void push_vline(float x, float y0, float y1, bool reverse);
    std::optional<ClippedEdges> clip_quad(Point p0, Point p1, Point p2);
    void clip_mono_quad(const Point src[3]);
    void push_quad(const Point pts[3], bool reverse);
    std::optional<ClippedEdges> clip_cubic(Point p0, Point p1, Point p2, Point p3);
    void clip_mono_cubic(const Point src[4]);
    void push_cubic(const Point pts[4], bool reverse);
};

struct EdgeClipperIter {
    PathEdgeIter edge_iter;
    Rect clip;
    bool can_cull_to_the_right = false;

    EdgeClipperIter() = default;
    static EdgeClipperIter new_(const Path& path, Rect clip, bool can_cull_to_the_right);
    std::optional<ClippedEdges> next();
};

} // namespace tiny_skia
