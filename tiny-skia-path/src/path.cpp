#include "path.hpp"
#include "path_builder.hpp"
#include "transform.hpp"
#include "path_geometry.hpp"
#include <algorithm>
#include <array>

namespace tiny_skia_path {

static size_t compute_quad_extremas(Point p0, Point p1, Point p2, std::array<Point,5>& extremas) {
    Point src[3] = {p0, p1, p2};
    size_t extrema_idx = 0;
    if (auto t = path_geometry::find_quad_extrema(p0.x, p1.x, p2.x)) {
        extremas[extrema_idx] = path_geometry::eval_quad_at(src, t->to_normalized());
        extrema_idx += 1;
    }
    if (auto t = path_geometry::find_quad_extrema(p0.y, p1.y, p2.y)) {
        extremas[extrema_idx] = path_geometry::eval_quad_at(src, t->to_normalized());
        extrema_idx += 1;
    }
    extremas[extrema_idx] = p2;
    return extrema_idx + 1;
}

static size_t compute_cubic_extremas(Point p0, Point p1, Point p2, Point p3, std::array<Point,5>& extremas) {
    auto ts0 = path_geometry::new_t_values();
    auto ts1 = path_geometry::new_t_values();
    size_t n0 = path_geometry::find_cubic_extrema(p0.x, p1.x, p2.x, p3.x, ts0);
    size_t n1 = path_geometry::find_cubic_extrema(p0.y, p1.y, p2.y, p3.y, ts1);
    size_t total_len = n0 + n1;
    Point src[4] = {p0, p1, p2, p3};
    size_t extrema_idx = 0;
    for (size_t i = 0; i < n0; ++i) {
        extremas[extrema_idx] = path_geometry::eval_cubic_pos_at(src, ts0.values[i].to_normalized());
        extrema_idx += 1;
    }
    for (size_t i = 0; i < n1; ++i) {
        extremas[extrema_idx] = path_geometry::eval_cubic_pos_at(src, ts1.values[i].to_normalized());
        extrema_idx += 1;
    }
    extremas[total_len] = p3;
    return total_len + 1;
}

std::optional<Rect> Path::compute_tight_bounds() const {
    if (points_.empty()) return std::nullopt;
    std::array<Point,5> extremas{};
    Point min = points_[0];
    Point max = points_[0];
    auto iter = segments();
    Point last_point = Point::zero();
    while (auto seg = iter.next()) {
        size_t count = 0;
        switch (seg->kind) {
            case PathSegment::Kind::MoveTo: extremas[0] = seg->p1; count = 1; break;
            case PathSegment::Kind::LineTo: extremas[0] = seg->p1; count = 1; break;
            case PathSegment::Kind::QuadTo: count = compute_quad_extremas(last_point, seg->p1, seg->p2, extremas); break;
            case PathSegment::Kind::CubicTo: count = compute_cubic_extremas(last_point, seg->p1, seg->p2, seg->p3, extremas); break;
            case PathSegment::Kind::Close: break;
        }
        last_point = iter.last_point;
        for (size_t i = 0; i < count; ++i) {
            min.x = std::min(min.x, extremas[i].x);
            min.y = std::min(min.y, extremas[i].y);
            max.x = std::max(max.x, extremas[i].x);
            max.y = std::max(max.y, extremas[i].y);
        }
    }
    return Rect::from_ltrb(min.x, min.y, max.x, max.y);
}

std::optional<Path> Path::transform(Transform ts) const {
    if (ts.is_identity()) return *this;
    Path out = *this;
    if (!out.points_.empty()) {
        ts.map_points(out.points_.data(), out.points_.size());
    }
    auto b = Rect::from_points(out.points_.data(), out.points_.size());
    if (!b) return std::nullopt;
    out.bounds_ = *b;
    return out;
}

PathSegmentsIter Path::segments() const {
    return PathSegmentsIter{this, 0, 0, false, Point::zero(), Point::zero()};
}

// Path::clear() && -> moved to free function Path_clear(Path&&) in path.hpp due to C++ circular dependency.

PathSegment PathSegmentsIter::auto_close() {
    if (is_auto_close && last_point != last_move_to) {
        verb_index -= 1;
        return PathSegment::LineTo(last_move_to);
    }
    return PathSegment::Close();
}

bool PathSegmentsIter::has_valid_tangent() const {
    PathSegmentsIter iter = *this;
    while (auto segment = iter.next()) {
        switch (segment->kind) {
            case PathSegment::Kind::MoveTo: return false;
            case PathSegment::Kind::LineTo:
                if (iter.last_point == segment->p1) continue;
                return true;
            case PathSegment::Kind::QuadTo:
                if (iter.last_point == segment->p1 && iter.last_point == segment->p2) continue;
                return true;
            case PathSegment::Kind::CubicTo:
                if (iter.last_point == segment->p1 && iter.last_point == segment->p2 && iter.last_point == segment->p3) continue;
                return true;
            case PathSegment::Kind::Close:
                return false;
        }
    }
    return false;
}

PathVerb PathSegmentsIter::curr_verb() const { return path->verbs_[verb_index - 1]; }

std::optional<PathVerb> PathSegmentsIter::next_verb() const {
    if (verb_index < path->verbs_.size()) return path->verbs_[verb_index];
    return std::nullopt;
}

std::optional<PathSegment> PathSegmentsIter::next() {
    if (verb_index < path->verbs_.size()) {
        PathVerb verb = path->verbs_[verb_index];
        verb_index += 1;
        switch (verb) {
            case PathVerb::Move:
                points_index += 1;
                last_move_to = path->points_[points_index - 1];
                last_point = last_move_to;
                return PathSegment::MoveTo(last_move_to);
            case PathVerb::Line:
                points_index += 1;
                last_point = path->points_[points_index - 1];
                return PathSegment::LineTo(last_point);
            case PathVerb::Quad:
                points_index += 2;
                last_point = path->points_[points_index - 1];
                return PathSegment::QuadTo(path->points_[points_index - 2], last_point);
            case PathVerb::Cubic:
                points_index += 3;
                last_point = path->points_[points_index - 1];
                return PathSegment::CubicTo(path->points_[points_index - 3], path->points_[points_index - 2], last_point);
            case PathVerb::Close: {
                auto seg = auto_close();
                last_point = last_move_to;
                return seg;
            }
        }
    }
    return std::nullopt;
}

} // namespace tiny_skia_path
