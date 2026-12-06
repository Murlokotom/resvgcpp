#include "edge_clipper.hpp"
#include "line_clipper.hpp"
#include "path_geometry.hpp"
#include "path64/cubic64.hpp"
#include "path64/line_cubic_intersections.hpp"
#include "path64/point64.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>

namespace tiny_skia {

using tiny_skia_path::NormalizedF32Exclusive;

static inline Point pts3(const Point* a, size_t i0) { return a[i0]; } // helper not needed

EdgeClipper EdgeClipper::new_(Rect clip, bool can_cull_to_the_right) {
    EdgeClipper c;
    c.clip = clip;
    c.can_cull_to_the_right = can_cull_to_the_right;
    c.edges.clear();
    return c;
}

void EdgeClipper::push_line(Point p0, Point p1) { edges.push_back(PathEdge::LineTo(p0, p1)); }

void EdgeClipper::push_vline(float x, float y0, float y1, bool reverse) {
    if (reverse) std::swap(y0, y1);
    edges.push_back(PathEdge::LineTo(Point::from_xy(x, y0), Point::from_xy(x, y1)));
}

std::optional<ClippedEdges> EdgeClipper::clip_line(Point p0, Point p1) {
    Point points[line_clipper::MAX_POINTS] = {Point::zero(), Point::zero(), Point::zero(), Point::zero()};
    Point src[2] = {p0, p1};
    auto pts = line_clipper::clip(src, clip, can_cull_to_the_right, points);
    if (!pts.empty()) {
        for (size_t i = 0; i + 1 < pts.size(); ++i) push_line(pts[i], pts[i + 1]);
    }
    if (edges.empty()) return std::nullopt;
    return edges;
}

static bool quick_reject(const Rect& bounds, const Rect& clip) {
    return bounds.top() >= clip.bottom() || bounds.bottom() <= clip.top();
}

static bool sort_increasing_y(const Point* src, size_t n, Point* dst) {
    if (src[0].y > src[n - 1].y) {
        for (size_t i = 0; i < n; ++i) dst[i] = src[n - 1 - i];
        return true;
    }
    for (size_t i = 0; i < n; ++i) dst[i] = src[i];
    return false;
}

static bool chop_mono_quad_at(float c0, float c1, float c2, float target, NormalizedF32Exclusive* t) {
    float a = c0 - c1 - c1 + c2;
    float b = 2.0f * (c1 - c0);
    float c = c0 - target;
    NormalizedF32Exclusive roots[3] = {NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY()};
    size_t count = tiny_skia_path::path_geometry::find_unit_quad_roots(a, b, c, roots);
    if (count != 0) { *t = roots[0]; return true; }
    return false;
}

static bool chop_mono_quad_at_x(const Point pts[3], float x, NormalizedF32Exclusive* t) { return chop_mono_quad_at(pts[0].x, pts[1].x, pts[2].x, x, t); }
static bool chop_mono_quad_at_y(const Point pts[3], float y, NormalizedF32Exclusive* t) { return chop_mono_quad_at(pts[0].y, pts[1].y, pts[2].y, y, t); }

static void chop_quad_in_y(const Rect& clip, Point pts[3]) {
    NormalizedF32Exclusive t = NormalizedF32Exclusive::ANY();
    Point tmp[5];
    if (pts[0].y < clip.top()) {
        if (chop_mono_quad_at_y(pts, clip.top(), &t)) {
            path_geometry::chop_quad_at(pts, t, tmp);
            tmp[2].y = clip.top();
            tmp[3].y = std::max(tmp[3].y, clip.top());
            pts[0] = tmp[2]; pts[1] = tmp[3];
        } else {
            for (int i=0;i<3;++i) if (pts[i].y < clip.top()) pts[i].y = clip.top();
        }
    }
    if (pts[2].y > clip.bottom()) {
        if (chop_mono_quad_at_y(pts, clip.bottom(), &t)) {
            path_geometry::chop_quad_at(pts, t, tmp);
            tmp[1].y = std::min(tmp[1].y, clip.bottom());
            tmp[2].y = clip.bottom();
            pts[1] = tmp[1]; pts[2] = tmp[2];
        } else {
            for (int i=0;i<3;++i) if (pts[i].y > clip.bottom()) pts[i].y = clip.bottom();
        }
    }
}

void EdgeClipper::push_quad(const Point pts[3], bool reverse) {
    if (reverse) edges.push_back(PathEdge::QuadTo(pts[2], pts[1], pts[0]));
    else edges.push_back(PathEdge::QuadTo(pts[0], pts[1], pts[2]));
}

void EdgeClipper::clip_mono_quad(const Point src[3]) {
    Point pts[3];
    bool reverse = sort_increasing_y(src, 3, pts);
    if (pts[2].y <= clip.top() || pts[0].y >= clip.bottom()) return;
    chop_quad_in_y(clip, pts);

    if (pts[0].x > pts[2].x) { std::swap(pts[0], pts[2]); reverse = !reverse; }
    assert(pts[0].x <= pts[1].x);
    assert(pts[1].x <= pts[2].x);

    if (pts[2].x <= clip.left()) { push_vline(clip.left(), pts[0].y, pts[2].y, reverse); return; }
    if (pts[0].x >= clip.right()) { if (!can_cull_to_the_right) push_vline(clip.right(), pts[0].y, pts[2].y, reverse); return; }

    NormalizedF32Exclusive t = NormalizedF32Exclusive::ANY();
    Point tmp[5];
    if (pts[0].x < clip.left()) {
        if (chop_mono_quad_at_x(pts, clip.left(), &t)) {
            path_geometry::chop_quad_at(pts, t, tmp);
            push_vline(clip.left(), tmp[0].y, tmp[2].y, reverse);
            tmp[2].x = clip.left();
            tmp[3].x = std::max(tmp[3].x, clip.left());
            pts[0] = tmp[2]; pts[1] = tmp[3];
        } else {
            push_vline(clip.left(), pts[0].y, pts[2].y, reverse);
            return;
        }
    }
    if (pts[2].x > clip.right()) {
        if (chop_mono_quad_at_x(pts, clip.right(), &t)) {
            path_geometry::chop_quad_at(pts, t, tmp);
            tmp[1].x = std::min(tmp[1].x, clip.right());
            tmp[2].x = clip.right();
            Point q0[3] = {tmp[0], tmp[1], tmp[2]};
            push_quad(q0, reverse);
            push_vline(clip.right(), tmp[2].y, tmp[4].y, reverse);
        } else {
            pts[1].x = std::min(pts[1].x, clip.right());
            pts[2].x = std::min(pts[2].x, clip.right());
            push_quad(pts, reverse);
        }
    } else {
        push_quad(pts, reverse);
    }
}

std::optional<ClippedEdges> EdgeClipper::clip_quad(Point p0, Point p1, Point p2) {
    Point pts[3] = {p0, p1, p2};
    auto bounds = Rect::from_points(pts, 3);
    if (bounds && !quick_reject(*bounds, clip)) {
        Point mono_y[5] = {Point::zero(),Point::zero(),Point::zero(),Point::zero(),Point::zero()};
        size_t count_y = path_geometry::chop_quad_at_y_extrema(pts, mono_y);
        for (size_t y = 0; y <= count_y; ++y) {
            Point mono_x[5] = {Point::zero(),Point::zero(),Point::zero(),Point::zero(),Point::zero()};
            Point y_points[3] = {mono_y[y*2], mono_y[y*2+1], mono_y[y*2+2]};
            size_t count_x = path_geometry::chop_quad_at_x_extrema(y_points, mono_x);
            for (size_t x = 0; x <= count_x; ++x) {
                Point x_points[3] = {mono_x[x*2], mono_x[x*2+1], mono_x[x*2+2]};
                clip_mono_quad(x_points);
            }
        }
    }
    if (edges.empty()) return std::nullopt;
    return edges;
}

// --- Cubic helpers ---

static bool too_big_for_reliable_float_math(const Rect& r) {
    float limit = static_cast<float>(1 << 22);
    return r.left() < -limit || r.top() < -limit || r.right() > limit || r.bottom() > limit;
}

static void chop_mono_cubic_at_x(const Point src[4], float x, Point dst[7]) {
    if (path_geometry::chop_mono_cubic_at_x(src, x, dst)) return;
    float src_values[4] = {src[0].x, src[1].x, src[2].x, src[3].x};
    // mono_cubic_closest_t
    auto mono_cubic_closest_t = [&](const float sv[4], float target) -> NormalizedF32Exclusive {
        double t = 0.5;
        double last_t;
        double best_t = t;
        double step = 0.25;
        double D = sv[0];
        double A = sv[3] + 3.0 * (sv[1] - sv[2]) - D;
        double B = 3.0 * (sv[2] - sv[1] - sv[1] + D);
        double C = 3.0 * (sv[1] - D);
        double tgt = target - D;
        double closest = tiny_skia_path::SCALAR_MAX;
        do {
            double loc = ((A * t + B) * t + C) * t;
            double dist = std::abs(loc - tgt);
            if (closest > dist) { closest = dist; best_t = t; }
            last_t = t;
            t += (loc < tgt) ? step : -step;
            step *= 0.5;
        } while (closest > 0.25 && last_t != t);
        auto n = NormalizedF32Exclusive::new_(static_cast<float>(best_t));
        return n ? *n : NormalizedF32Exclusive::new_bounded(static_cast<float>(best_t));
    };
    tiny_skia_path::path_geometry::chop_cubic_at2(src, mono_cubic_closest_t(src_values, x), dst);
}

static void chop_mono_cubic_at_y(const Point src[4], float y, Point dst[7]) {
    if (path_geometry::chop_mono_cubic_at_y(src, y, dst)) return;
    float src_values[4] = {src[0].y, src[1].y, src[2].y, src[3].y};
    auto mono_cubic_closest_t = [&](const float sv[4], float target) -> NormalizedF32Exclusive {
        double t = 0.5; double last_t; double best_t = t; double step = 0.25;
        double D = sv[0];
        double A = sv[3] + 3.0 * (sv[1] - sv[2]) - D;
        double B = 3.0 * (sv[2] - sv[1] - sv[1] + D);
        double Cc = 3.0 * (sv[1] - D);
        double tgt = target - D;
        double closest = tiny_skia_path::SCALAR_MAX;
        do {
            double loc = ((A * t + B) * t + Cc) * t;
            double dist = std::abs(loc - tgt);
            if (closest > dist) { closest = dist; best_t = t; }
            last_t = t; t += (loc < tgt) ? step : -step; step *= 0.5;
        } while (closest > 0.25 && last_t != t);
        auto n = NormalizedF32Exclusive::new_(static_cast<float>(best_t));
        return n ? *n : NormalizedF32Exclusive::new_bounded(static_cast<float>(best_t));
    };
    tiny_skia_path::path_geometry::chop_cubic_at2(src, mono_cubic_closest_t(src_values, y), dst);
}

static void chop_cubic_in_y(const Rect& clip, Point pts[4]) {
    if (pts[0].y < clip.top()) {
        Point tmp[7];
        chop_mono_cubic_at_y(pts, clip.top(), tmp);
        if (tmp[3].y < clip.top() && tmp[4].y < clip.top() && tmp[5].y < clip.top()) {
            Point tmp2[4] = {tmp[3], tmp[4], tmp[5], tmp[6]};
            chop_mono_cubic_at_y(tmp2, clip.top(), tmp);
        }
        tmp[3].y = clip.top();
        tmp[4].y = std::max(tmp[4].y, clip.top());
        pts[0] = tmp[3]; pts[1] = tmp[4]; pts[2] = tmp[5];
    }
    if (pts[3].y > clip.bottom()) {
        Point tmp[7];
        chop_mono_cubic_at_y(pts, clip.bottom(), tmp);
        tmp[3].y = clip.bottom();
        tmp[2].y = std::min(tmp[2].y, clip.bottom());
        pts[1] = tmp[1]; pts[2] = tmp[2]; pts[3] = tmp[3];
    }
}

void EdgeClipper::push_cubic(const Point pts[4], bool reverse) {
    if (reverse) edges.push_back(PathEdge::CubicTo(pts[3], pts[2], pts[1], pts[0]));
    else edges.push_back(PathEdge::CubicTo(pts[0], pts[1], pts[2], pts[3]));
}

void EdgeClipper::clip_mono_cubic(const Point src[4]) {
    Point pts[4];
    bool reverse = sort_increasing_y(src, 4, pts);
    if (pts[3].y <= clip.top() || pts[0].y >= clip.bottom()) return;
    chop_cubic_in_y(clip, pts);

    if (pts[0].x > pts[3].x) { std::swap(pts[0], pts[3]); std::swap(pts[1], pts[2]); reverse = !reverse; }

    if (pts[3].x <= clip.left()) { push_vline(clip.left(), pts[0].y, pts[3].y, reverse); return; }
    if (pts[0].x >= clip.right()) { if (!can_cull_to_the_right) push_vline(clip.right(), pts[0].y, pts[3].y, reverse); return; }

    if (pts[0].x < clip.left()) {
        Point tmp[7];
        chop_mono_cubic_at_x(pts, clip.left(), tmp);
        push_vline(clip.left(), tmp[0].y, tmp[3].y, reverse);
        tmp[3].x = clip.left();
        tmp[4].x = std::max(tmp[4].x, clip.left());
        pts[0] = tmp[3]; pts[1] = tmp[4]; pts[2] = tmp[5];
    }
    if (pts[3].x > clip.right()) {
        Point tmp[7];
        chop_mono_cubic_at_x(pts, clip.right(), tmp);
        tmp[3].x = clip.right();
        tmp[2].x = std::min(tmp[2].x, clip.right());
        Point c[4] = {tmp[0], tmp[1], tmp[2], tmp[3]};
        push_cubic(c, reverse);
        push_vline(clip.right(), tmp[3].y, tmp[6].y, reverse);
    } else {
        push_cubic(pts, reverse);
    }
}

std::optional<ClippedEdges> EdgeClipper::clip_cubic(Point p0, Point p1, Point p2, Point p3) {
    Point pts4[4] = {p0, p1, p2, p3};
    auto bounds = Rect::from_points(pts4, 4);
    if (!bounds) { if (edges.empty()) return std::nullopt; return edges; }
    if (bounds->bottom() > clip.top() && bounds->top() < clip.bottom()) {
        if (too_big_for_reliable_float_math(*bounds)) {
            return clip_line(p0, p3);
        } else {
            Point mono_y[10];
            for(int i=0;i<10;++i) mono_y[i]=Point::zero();
            size_t count_y = path_geometry::chop_cubic_at_y_extrema(pts4, mono_y);
            for (size_t y = 0; y <= count_y; ++y) {
                Point mono_x[10];
                for(int i=0;i<10;++i) mono_x[i]=Point::zero();
                Point y_points[4] = {mono_y[y*3], mono_y[y*3+1], mono_y[y*3+2], mono_y[y*3+3]};
                size_t count_x = path_geometry::chop_cubic_at_x_extrema(y_points, mono_x);
                for (size_t x = 0; x <= count_x; ++x) {
                    Point x_points[4] = {mono_x[x*3], mono_x[x*3+1], mono_x[x*3+2], mono_x[x*3+3]};
                    clip_mono_cubic(x_points);
                }
            }
        }
    }
    if (edges.empty()) return std::nullopt;
    return edges;
}

// --- EdgeClipperIter ---

EdgeClipperIter EdgeClipperIter::new_(const Path& path, Rect clip, bool can_cull_to_the_right) {
    EdgeClipperIter it;
    it.edge_iter = tiny_skia::edge_iter(path);
    it.clip = clip;
    it.can_cull_to_the_right = can_cull_to_the_right;
    return it;
}

std::optional<ClippedEdges> EdgeClipperIter::next() {
    while (auto edge = edge_iter.next()) {
        auto clipper = EdgeClipper::new_(clip, can_cull_to_the_right);
        if (edge->kind == PathEdgeKind::LineTo) {
            if (auto e = clipper.clip_line(edge->p0, edge->p1)) return e;
        } else if (edge->kind == PathEdgeKind::QuadTo) {
            if (auto e = clipper.clip_quad(edge->p0, edge->p1, edge->p2)) return e;
        } else if (edge->kind == PathEdgeKind::CubicTo) {
            if (auto e = clipper.clip_cubic(edge->p0, edge->p1, edge->p2, edge->p3)) return e;
        }
    }
    return std::nullopt;
}

} // namespace tiny_skia

