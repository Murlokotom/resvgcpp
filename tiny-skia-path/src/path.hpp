// Port of tiny-skia-path/src/path.rs

#pragma once

#include <vector>
#include <optional>
#include <cstddef>
#include <string>
#include "lib.hpp"
#include "rect.hpp"

namespace tiny_skia_path {

struct Transform;
struct StrokeDash;
struct Stroke;

enum class PathVerb {
    Move,
    Line,
    Quad,
    Cubic,
    Close,
};

struct PathSegment {
    enum class Kind { MoveTo, LineTo, QuadTo, CubicTo, Close } kind;
    Point p1{};
    Point p2{};
    Point p3{};

    static PathSegment MoveTo(Point p) { return {Kind::MoveTo, p, {}, {}}; }
    static PathSegment LineTo(Point p) { return {Kind::LineTo, p, {}, {}}; }
    static PathSegment QuadTo(Point a, Point b) { return {Kind::QuadTo, a, b, {}}; }
    static PathSegment CubicTo(Point a, Point b, Point c) { return {Kind::CubicTo, a, b, c}; }
    static PathSegment Close() { return {Kind::Close, {}, {}, {}}; }

    bool operator==(const PathSegment&) const = default;
};

struct Path;

struct PathSegmentsIter {
    const Path* path = nullptr;
    size_t verb_index = 0;
    size_t points_index = 0;
    bool is_auto_close = false;
    Point last_move_to = Point::zero();
    Point last_point = Point::zero();

    void set_auto_close(bool flag) { is_auto_close = flag; }
    PathSegment auto_close();
    bool has_valid_tangent() const;
    PathVerb curr_verb() const;
    std::optional<PathVerb> next_verb() const;
    std::optional<PathSegment> next();
};

struct Path {
    std::vector<PathVerb> verbs_;
    std::vector<Point> points_;
    Rect bounds_;

    size_t len() const { return verbs_.size(); }
    bool is_empty() const { return verbs_.empty(); }
    Rect bounds() const { return bounds_; }
    std::optional<Rect> compute_tight_bounds() const;
    const std::vector<PathVerb>& verbs() const { return verbs_; }
    const std::vector<Point>& points() const { return points_; }

    std::optional<Path> transform(Transform ts) const;
    std::optional<Path> dash(const StrokeDash& dash, float resolution_scale) const;
    std::optional<Path> stroke(const Stroke& stroke, float resolution_scale) const;
    PathSegmentsIter segments() const;
    // clear() moved to free function Path_clear(Path&&) due to C++ circular dependency.

    bool operator==(const Path& other) const {
        return verbs_ == other.verbs_ && points_ == other.points_ && bounds_ == other.bounds_;
    }
};

} // namespace tiny_skia_path
