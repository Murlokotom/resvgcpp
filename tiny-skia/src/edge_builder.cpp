#include "edge_builder.hpp"
#include "edge_clipper.hpp"
#include "path_geometry.hpp"
#include <cassert>

namespace tiny_skia {

std::optional<ShiftedIntRect> ShiftedIntRect::new_(const ScreenIntRect& rect, int32_t shift) {
    auto shifted = ScreenIntRect::from_xywh(
        static_cast<uint32_t>(rect.x() << shift),
        static_cast<uint32_t>(rect.y() << shift),
        static_cast<uint32_t>(rect.width() << shift),
        static_cast<uint32_t>(rect.height() << shift));
    if (!shifted) return std::nullopt;
    return ShiftedIntRect{*shifted, shift};
}

ScreenIntRect ShiftedIntRect::recover() const {
    auto r = ScreenIntRect::from_xywh(
        static_cast<uint32_t>(shifted_.x() >> shift),
        static_cast<uint32_t>(shifted_.y() >> shift),
        static_cast<uint32_t>(shifted_.width() >> shift),
        static_cast<uint32_t>(shifted_.height() >> shift));
    assert(r.has_value());
    return *r;
}

PathEdgeIter edge_iter(const Path& path) {
    PathEdgeIter it;
    it.path = &path;
    it.verb_index = 0;
    it.points_index = 0;
    it.move_to = Point::zero();
    it.needs_close_line = false;
    return it;
}

std::optional<PathEdge> PathEdgeIter::close_line() {
    needs_close_line = false;
    const auto& pts = path->points();
    return PathEdge::LineTo(pts[points_index - 1], move_to);
}

std::optional<PathEdge> PathEdgeIter::next() {
    const auto& verbs = path->verbs();
    const auto& pts = path->points();
    if (verb_index < verbs.size()) {
        tiny_skia_path::PathVerb verb = verbs[verb_index];
        verb_index += 1;
        switch (verb) {
            case tiny_skia_path::PathVerb::Move:
                if (needs_close_line) {
                    auto res = close_line();
                    move_to = pts[points_index];
                    points_index += 1;
                    return res;
                }
                move_to = pts[points_index];
                points_index += 1;
                return next();
            case tiny_skia_path::PathVerb::Close:
                if (needs_close_line) return close_line();
                return next();
            default: {
                needs_close_line = true;
                if (verb == tiny_skia_path::PathVerb::Line) {
                    auto e = PathEdge::LineTo(pts[points_index - 1], pts[points_index + 0]);
                    points_index += 1;
                    return e;
                } else if (verb == tiny_skia_path::PathVerb::Quad) {
                    auto e = PathEdge::QuadTo(pts[points_index - 1], pts[points_index + 0], pts[points_index + 1]);
                    points_index += 2;
                    return e;
                } else if (verb == tiny_skia_path::PathVerb::Cubic) {
                    auto e = PathEdge::CubicTo(pts[points_index - 1], pts[points_index + 0], pts[points_index + 1], pts[points_index + 2]);
                    points_index += 3;
                    return e;
                } else {
                    assert(false);
                    return std::nullopt;
                }
            }
        }
    } else if (needs_close_line) {
        return close_line();
    }
    return std::nullopt;
}

BasicEdgeBuilder::BasicEdgeBuilder(int32_t clip_shift_) {
    edges.clear();
    edges.reserve(64);
    clip_shift = clip_shift_;
}

static Combine combine_vertical(const LineEdge& edge, LineEdge* last) {
    if (last->dx != 0 || edge.x != last->x) return Combine::No;
    if (edge.winding == last->winding) {
        if (edge.last_y + 1 == last->first_y) { last->first_y = edge.first_y; return Combine::Partial; }
        else if (edge.first_y == last->last_y + 1) { last->last_y = edge.last_y; return Combine::Partial; }
        else return Combine::No;
    }
    if (edge.first_y == last->first_y) {
        if (edge.last_y == last->last_y) return Combine::Total;
        else if (edge.last_y < last->last_y) { last->first_y = edge.last_y + 1; return Combine::Partial; }
        else { last->first_y = last->last_y + 1; last->last_y = edge.last_y; last->winding = edge.winding; return Combine::Partial; }
    }
    if (edge.last_y == last->last_y) {
        if (edge.first_y > last->first_y) last->last_y = edge.first_y - 1;
        else { last->last_y = last->first_y - 1; last->first_y = edge.first_y; last->winding = edge.winding; }
        return Combine::Partial;
    }
    return Combine::No;
}

std::optional<std::vector<Edge>> BasicEdgeBuilder::build_edges(const Path& path, const ShiftedIntRect* clip, int32_t clip_shift) {
    bool can_cull_to_the_right = false;
    BasicEdgeBuilder builder(clip_shift);
    if (!builder.build(path, clip, can_cull_to_the_right)) {
        return std::nullopt;
    }
    if (builder.edges.size() < 2) return std::nullopt;
    return std::move(builder.edges);
}

bool BasicEdgeBuilder::build(const Path& path, const ShiftedIntRect* clip, bool can_cull_to_the_right) {
    if (clip) {
        auto clip_r = clip->recover().to_rect();
        auto iter = EdgeClipperIter::new_(path, clip_r, can_cull_to_the_right);
        while (auto clipped = iter.next()) {
            for (const auto& edge : *clipped) {
                if (edge.kind == PathEdgeKind::LineTo) {
                    if (!edge.p0.is_finite() || !edge.p1.is_finite()) return false;
                    Point pts[2] = {edge.p0, edge.p1};
                    push_line(pts);
                } else if (edge.kind == PathEdgeKind::QuadTo) {
                    if (!edge.p0.is_finite() || !edge.p1.is_finite() || !edge.p2.is_finite()) return false;
                    Point pts[3] = {edge.p0, edge.p1, edge.p2};
                    push_quad(pts);
                } else if (edge.kind == PathEdgeKind::CubicTo) {
                    if (!edge.p0.is_finite() || !edge.p1.is_finite() || !edge.p2.is_finite() || !edge.p3.is_finite()) return false;
                    Point pts[4] = {edge.p0, edge.p1, edge.p2, edge.p3};
                    push_cubic(pts);
                }
            }
        }
    } else {
        auto it = edge_iter(path);
        while (auto edge = it.next()) {
            if (edge->kind == PathEdgeKind::LineTo) {
                Point pts[2] = {edge->p0, edge->p1};
                push_line(pts);
            } else if (edge->kind == PathEdgeKind::QuadTo) {
                Point points[3] = {edge->p0, edge->p1, edge->p2};
                Point mono_x[5] = {Point::zero(), Point::zero(), Point::zero(), Point::zero(), Point::zero()};
                size_t n = path_geometry::chop_quad_at_y_extrema(points, mono_x);
                for (size_t i = 0; i <= n; ++i) {
                    push_quad(&mono_x[i * 2]);
                }
            } else if (edge->kind == PathEdgeKind::CubicTo) {
                Point points[4] = {edge->p0, edge->p1, edge->p2, edge->p3};
                Point mono_y[10];
                for (int i = 0; i < 10; ++i) mono_y[i] = Point::zero();
                size_t n = path_geometry::chop_cubic_at_y_extrema(points, mono_y);
                for (size_t i = 0; i <= n; ++i) {
                    push_cubic(&mono_y[i * 3]);
                }
            }
        }
    }
    return true;
}

void BasicEdgeBuilder::push_line(const Point points[2]) {
    auto e = LineEdge::new_(points[0], points[1], clip_shift);
    if (!e) return;
    Combine combine = Combine::No;
    if (e->is_vertical() && !edges.empty()) {
        if (auto* last = std::get_if<LineEdge>(&edges.back().v)) {
            combine = combine_vertical(*e, last);
        }
    }
    if (combine == Combine::Total) { edges.pop_back(); }
    else if (combine == Combine::Partial) { /* last modified */ }
    else { edges.push_back(Edge(*e)); }
}

void BasicEdgeBuilder::push_quad(const Point* points) {
    Point pts[3] = {points[0], points[1], points[2]};
    auto e = QuadraticEdge::new_(pts, clip_shift);
    if (e) edges.push_back(Edge(*e));
}

void BasicEdgeBuilder::push_cubic(const Point* points) {
    Point pts[4] = {points[0], points[1], points[2], points[3]};
    auto e = CubicEdge::new_(pts, clip_shift);
    if (e) edges.push_back(Edge(*e));
}

} // namespace tiny_skia


