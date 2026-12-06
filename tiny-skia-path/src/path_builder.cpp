#include "path_builder.hpp"
#include "path_geometry.hpp"
#include "scalar.hpp"
#include <cassert>

namespace tiny_skia_path {

PathBuilder PathBuilder::with_capacity(size_t verbs_capacity, size_t points_capacity) {
    PathBuilder pb;
    pb.verbs.reserve(verbs_capacity);
    pb.points.reserve(points_capacity);
    pb.last_move_to_index = 0;
    pb.move_to_required = true;
    return pb;
}

Path PathBuilder::from_rect(const Rect& rect) {
    std::vector<PathVerb> verbs = {PathVerb::Move, PathVerb::Line, PathVerb::Line, PathVerb::Line, PathVerb::Close};
    std::vector<Point> points = {
        Point::from_xy(rect.left(), rect.top()),
        Point::from_xy(rect.right(), rect.top()),
        Point::from_xy(rect.right(), rect.bottom()),
        Point::from_xy(rect.left(), rect.bottom()),
    };
    return Path{std::move(verbs), std::move(points), rect};
}

std::optional<Path> PathBuilder::from_circle(float cx, float cy, float radius) {
    PathBuilder b = PathBuilder::new_();
    b.push_circle(cx, cy, radius);
    return std::move(b).finish();
}

std::optional<Path> PathBuilder::from_oval(const Rect& oval) {
    PathBuilder b = PathBuilder::new_();
    b.push_oval(oval);
    return std::move(b).finish();
}

void PathBuilder::reserve(size_t additional_verbs, size_t additional_points) {
    verbs.reserve(verbs.size() + additional_verbs);
    points.reserve(points.size() + additional_points);
}

void PathBuilder::move_to(float x, float y) {
    if (!verbs.empty() && verbs.back() == PathVerb::Move) {
        points.back() = Point::from_xy(x, y);
    } else {
        last_move_to_index = points.size();
        move_to_required = false;
        verbs.push_back(PathVerb::Move);
        points.push_back(Point::from_xy(x, y));
    }
}

void PathBuilder::inject_move_to_if_needed() {
    if (move_to_required) {
        if (last_move_to_index < points.size()) {
            Point p = points[last_move_to_index];
            move_to(p.x, p.y);
        } else {
            move_to(0.0f, 0.0f);
        }
    }
}

void PathBuilder::line_to(float x, float y) {
    inject_move_to_if_needed();
    verbs.push_back(PathVerb::Line);
    points.push_back(Point::from_xy(x, y));
}

void PathBuilder::quad_to(float x1, float y1, float x, float y) {
    inject_move_to_if_needed();
    verbs.push_back(PathVerb::Quad);
    points.push_back(Point::from_xy(x1, y1));
    points.push_back(Point::from_xy(x, y));
}

void PathBuilder::quad_to_pt(Point p1, Point p) { quad_to(p1.x, p1.y, p.x, p.y); }

void PathBuilder::conic_to(float x1, float y1, float x, float y, float weight) {
    if (!(weight > 0.0f)) {
        line_to(x, y);
    } else if (!std::isfinite(weight)) {
        line_to(x1, y1);
        line_to(x, y);
    } else if (weight == 1.0f) {
        quad_to(x1, y1, x, y);
    } else {
        inject_move_to_if_needed();
        auto last = last_point();
        if (!last) return;
        auto quadder = path_geometry::AutoConicToQuads::compute(*last, Point::from_xy(x1, y1), Point::from_xy(x, y), weight);
        if (quadder) {
            size_t offset = 1;
            for (size_t i = 0; i < quadder->len; ++i) {
                Point pt1 = quadder->points[offset + 0];
                Point pt2 = quadder->points[offset + 1];
                quad_to(pt1.x, pt1.y, pt2.x, pt2.y);
                offset += 2;
            }
        }
    }
}

void PathBuilder::conic_points_to(Point pt1, Point pt2, float weight) { conic_to(pt1.x, pt1.y, pt2.x, pt2.y, weight); }

void PathBuilder::cubic_to(float x1, float y1, float x2, float y2, float x, float y) {
    inject_move_to_if_needed();
    verbs.push_back(PathVerb::Cubic);
    points.push_back(Point::from_xy(x1, y1));
    points.push_back(Point::from_xy(x2, y2));
    points.push_back(Point::from_xy(x, y));
}

void PathBuilder::cubic_to_pt(Point p1, Point p2, Point p) { cubic_to(p1.x, p1.y, p2.x, p2.y, p.x, p.y); }

void PathBuilder::close() {
    if (!verbs.empty()) {
        if (verbs.back() != PathVerb::Close) {
            verbs.push_back(PathVerb::Close);
        }
    }
    move_to_required = true;
}

std::optional<Point> PathBuilder::last_point() const {
    if (points.empty()) return std::nullopt;
    return points.back();
}

void PathBuilder::set_last_point(Point pt) {
    if (!points.empty()) points.back() = pt;
    else move_to(pt.x, pt.y);
}

bool PathBuilder::is_zero_length_since_point(size_t start_pt_index) const {
    size_t count = points.size() - start_pt_index;
    if (count < 2) return true;
    Point first = points[start_pt_index];
    for (size_t i = 1; i < count; ++i) {
        if (!(first == points[start_pt_index + i])) return false;
    }
    return true;
}

void PathBuilder::push_rect(const Rect& rect) {
    move_to(rect.left(), rect.top());
    line_to(rect.right(), rect.top());
    line_to(rect.right(), rect.bottom());
    line_to(rect.left(), rect.bottom());
    close();
}

void PathBuilder::push_oval(const Rect& oval) {
    float cx = scalar::half(oval.left()) + scalar::half(oval.right());
    float cy = scalar::half(oval.top()) + scalar::half(oval.bottom());

    Point oval_points[4] = {
        Point::from_xy(cx, oval.bottom()),
        Point::from_xy(oval.left(), cy),
        Point::from_xy(cx, oval.top()),
        Point::from_xy(oval.right(), cy),
    };

    Point rect_points[4] = {
        Point::from_xy(oval.right(), oval.bottom()),
        Point::from_xy(oval.left(), oval.bottom()),
        Point::from_xy(oval.left(), oval.top()),
        Point::from_xy(oval.right(), oval.top()),
    };

    float weight = SCALAR_ROOT_2_OVER_2;
    move_to(oval_points[3].x, oval_points[3].y);
    for (int i = 0; i < 4; ++i) {
        conic_points_to(rect_points[i], oval_points[i], weight);
    }
    close();
}

void PathBuilder::push_circle(float x, float y, float r) {
    auto rect = Rect::from_xywh(x - r, y - r, r + r, r + r);
    if (rect) push_oval(*rect);
}

void PathBuilder::push_path(const Path& other) {
    last_move_to_index = points.size();
    verbs.insert(verbs.end(), other.verbs_.begin(), other.verbs_.end());
    points.insert(points.end(), other.points_.begin(), other.points_.end());
}

void PathBuilder::push_path_builder(const PathBuilder& other) {
    if (other.is_empty()) return;
    if (last_move_to_index != 0) {
        last_move_to_index = points.size() + other.last_move_to_index;
    }
    verbs.insert(verbs.end(), other.verbs.begin(), other.verbs.end());
    points.insert(points.end(), other.points.begin(), other.points.end());
}

void PathBuilder::reverse_path_to(const PathBuilder& other) {
    if (other.is_empty()) return;
    assert(other.verbs[0] == PathVerb::Move);
    size_t points_offset = other.points.size() - 1;
    for (auto it = other.verbs.rbegin(); it != other.verbs.rend(); ++it) {
        PathVerb verb = *it;
        switch (verb) {
            case PathVerb::Move:
                goto done;
            case PathVerb::Line: {
                Point pt = other.points[points_offset - 1];
                points_offset -= 1;
                line_to(pt.x, pt.y);
                break;
            }
            case PathVerb::Quad: {
                Point pt1 = other.points[points_offset - 1];
                Point pt2 = other.points[points_offset - 2];
                points_offset -= 2;
                quad_to(pt1.x, pt1.y, pt2.x, pt2.y);
                break;
            }
            case PathVerb::Cubic: {
                Point pt1 = other.points[points_offset - 1];
                Point pt2 = other.points[points_offset - 2];
                Point pt3 = other.points[points_offset - 3];
                points_offset -= 3;
                cubic_to(pt1.x, pt1.y, pt2.x, pt2.y, pt3.x, pt3.y);
                break;
            }
            case PathVerb::Close:
                break;
        }
    }
done:;
}

void PathBuilder::clear() {
    verbs.clear();
    points.clear();
    last_move_to_index = 0;
    move_to_required = true;
}

std::optional<Path> PathBuilder::finish() && {
    if (is_empty()) return std::nullopt;
    if (verbs.size() == 1) return std::nullopt;
    auto b = Rect::from_points(points.data(), points.size());
    if (!b) return std::nullopt;
    return Path{std::move(verbs), std::move(points), *b};
}

} // namespace tiny_skia_path

