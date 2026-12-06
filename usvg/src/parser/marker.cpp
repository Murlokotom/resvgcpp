// Port of usvg/src/parser/marker.rs

#include "parser/marker.hpp"

#include <cmath>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "parser/svgtree/mod.hpp"
#include "tiny-skia-path/src/floating_point.hpp"
#include "tiny-skia-path/src/path_builder.hpp"
#include "tiny-skia-path/src/rect.hpp"
#include "tiny-skia-path/src/size.hpp"
#include "parser/style.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/angle.hpp"
#include "svgtypes/src/aspect_ratio.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/length.hpp"
#include "svgtypes/src/viewbox.hpp"

namespace usvg::parser::marker {

namespace {

using tiny_skia_path::Point;

// Similar to `tiny_skia_path::PathSegment`, but without the `QuadTo`.
struct Segment {
    enum class Kind { MoveTo, LineTo, CubicTo, Close } kind;
    Point p1{};
    Point p2{};
    Point p3{};

    static Segment MoveTo(Point p) { return {Kind::MoveTo, p, {}, {}}; }
    static Segment LineTo(Point p) { return {Kind::LineTo, p, {}, {}}; }
    static Segment CubicTo(Point a, Point b, Point c) { return {Kind::CubicTo, a, b, c}; }
    static Segment Close() { return {Kind::Close, {}, {}, {}}; }
};

bool same_point(Point a, Point b) {
    // Port of ApproxEqUlps: compare ULP distance against 4.
    auto approx_eq_ulps = [](float a_, float b_) -> bool {
        if (std::isnan(a_) || std::isnan(b_)) return false;
        if (a_ == b_) return true;
        union { float f; uint32_t u; } ua{a_}, ub{b_};
        bool aneg = ua.u & 0x80000000u;
        bool bneg = ub.u & 0x80000000u;
        if (aneg != bneg) return a_ == 0.0f && b_ == 0.0f;
        return ua.u > ub.u ? ua.u - ub.u <= 4u : ub.u - ua.u <= 4u;
    };
    return approx_eq_ulps(a.x, b.x) && approx_eq_ulps(a.y, b.y);
}

enum class MarkerKind { Start, Middle, End };

enum class MarkerOrientationKind { Auto, AutoStartReverse, Angle };
struct MarkerOrientation {
    MarkerOrientationKind kind = MarkerOrientationKind::Angle;
    float angle = 0.0f;
};

} // namespace

// Port of marker.rs marker::is_valid.
bool is_valid(const svgtree::Node& node) {
    // `marker-*` attributes cannot be set on shapes inside a `clipPath`.
    for (const svgtree::Node& n : node.ancestors()) {
        if (auto tn = n.tag_name(); tn && *tn == svgtree::EId::ClipPath) {
            return false;
        }
    }

    bool start = node.find_attribute(svgtree::AId::MarkerStart).has_value();
    bool mid = node.find_attribute(svgtree::AId::MarkerMid).has_value();
    bool end = node.find_attribute(svgtree::AId::MarkerEnd).has_value();
    return start || mid || end;
}

namespace {

// Port of svgtree/mod.rs FromValue for SvgNode (used for `marker-*` FuncIRIs).
svgtree::Node find_attribute_node(const svgtree::Node& node, svgtree::AId aid) {
    auto value = node.find_attribute(aid);
    if (!value) return svgtree::Node();

    // Not AId::Href, so parse as FuncIRI and use the IRI part.
    auto iri = svgtypes::FuncIRI::from_str(*value);
    if (iri.is_err()) return svgtree::Node();
    return node.document()->element_by_id(iri.unwrap().value);
}

// Port of marker.rs convert_rect.
std::optional<tiny_skia_path::NonZeroRect> convert_rect(const svgtree::Node& node,
                                                        const converter::State& state) {
    // Rust: node.convert_user_length(aid, state, def) - reads the node attribute
    // (parsed as a Length) and falls back to the default value.
    auto conv = [&node, &state](svgtree::AId aid, svgtypes::Length def) -> float {
        if (auto a = node.attribute(aid)) {
            auto l = svgtypes::length_from_str(*a);
            if (l.is_ok()) {
                return units::convert_user_length(l.unwrap(), node, aid, state);
            }
        }
        return units::convert_user_length(def, node, aid, state);
    };
    return tiny_skia_path::NonZeroRect::from_xywh(
        conv(svgtree::AId::RefX, svgtypes::Length::zero()),
        conv(svgtree::AId::RefY, svgtypes::Length::zero()),
        conv(svgtree::AId::MarkerWidth, svgtypes::Length::new_number(3.0)),
        conv(svgtree::AId::MarkerHeight, svgtypes::Length::new_number(3.0)));
}

// Port of marker.rs convert_orientation.
MarkerOrientation convert_orientation(const svgtree::Node& node) {
    auto orient = node.attribute(svgtree::AId::Orient);
    if (orient && *orient == "auto") return {MarkerOrientationKind::Auto, 0.0f};
    if (orient && *orient == "auto-start-reverse") return {MarkerOrientationKind::AutoStartReverse, 0.0f};
    // Port of FromValue for svgtypes::Angle: parse or default to Angle(0.0).
    if (orient) {
        auto angle = svgtypes::angle_from_str(*orient);
        if (angle.is_ok()) {
            return {MarkerOrientationKind::Angle, static_cast<float>(angle.unwrap().to_degrees())};
        }
    }
    return {MarkerOrientationKind::Angle, 0.0f};
}

// Port of marker.rs quad_to_curve.
std::tuple<Point, Point, Point> quad_to_curve(Point prev, Point p1, Point p) {
    auto calc = [](float n1, float n2) -> float {
        return (n1 + n2 * 2.0f) / 3.0f;
    };

    return {Point::from_xy(calc(prev.x, p1.x), calc(prev.y, p1.y)),
            Point::from_xy(calc(p.x, p1.x), calc(p.y, p1.y)),
            p};
}

// Port of marker.rs get_subpath_start.
Point get_subpath_start(const std::vector<Segment>& segments, size_t idx) {
    // Rust: `segments.iter().rev().skip(segments.len() - idx)`, i.e. after
    // skipping `len - idx` items from the end, the first candidate is the
    // segment at `idx - 1` and the scan continues down to 0.
    for (size_t i = idx; i-- > 0;) {
        if (segments[i].kind == Segment::Kind::MoveTo) {
            return segments[i].p1;
        }
    }

    return Point::zero();
}

// Port of marker.rs get_prev_vertex.
Point get_prev_vertex(const std::vector<Segment>& segments, size_t idx) {
    const Segment& seg = segments[idx - 1];
    switch (seg.kind) {
        case Segment::Kind::MoveTo: return seg.p1;
        case Segment::Kind::LineTo: return seg.p1;
        case Segment::Kind::CubicTo: return seg.p3;
        case Segment::Kind::Close: return get_subpath_start(segments, idx);
    }
    return Point::zero();
}

// Port of marker.rs start_tangent: returns (from, to).
std::optional<std::pair<Point, Point>> start_tangent(const std::vector<Segment>& path, size_t idx) {
    Point towards[3];
    switch (path[idx].kind) {
        case Segment::Kind::MoveTo: return std::nullopt;
        case Segment::Kind::LineTo: towards[0] = towards[1] = towards[2] = path[idx].p1; break;
        case Segment::Kind::CubicTo:
            towards[0] = path[idx].p1;
            towards[1] = path[idx].p2;
            towards[2] = path[idx].p3;
            break;
        case Segment::Kind::Close:
            towards[0] = towards[1] = towards[2] = get_subpath_start(path, idx);
            break;
    }
    Point from = get_prev_vertex(path, idx);
    for (const Point& p : towards) {
        if (!same_point(from, p)) return std::make_pair(from, p);
    }
    return std::nullopt;
}

// Port of marker.rs end_tangent: returns (from, to).
std::optional<std::pair<Point, Point>> end_tangent(const std::vector<Segment>& path, size_t idx) {
    Point to{};
    Point from[3];
    switch (path[idx].kind) {
        case Segment::Kind::MoveTo: return std::nullopt;
        case Segment::Kind::LineTo:
            to = path[idx].p1;
            from[0] = from[1] = from[2] = get_prev_vertex(path, idx);
            break;
        case Segment::Kind::CubicTo:
            to = path[idx].p3;
            from[0] = path[idx].p2;
            from[1] = path[idx].p1;
            from[2] = get_prev_vertex(path, idx);
            break;
        case Segment::Kind::Close:
            to = get_subpath_start(path, idx);
            from[0] = from[1] = from[2] = get_prev_vertex(path, idx);
            break;
    }
    for (const Point& p : from) {
        if (!same_point(p, to)) return std::make_pair(p, to);
    }
    return std::nullopt;
}

// Port of marker.rs calc_angle.
float calc_angle(std::pair<Point, Point> in, std::pair<Point, Point> out) {
    auto [a, b] = in;
    auto [c, d] = out;

    constexpr float kPi = 3.14159265358979323846f;       // std::f32::consts::PI
    constexpr float kFracPi2 = 1.57079632679489661923f;  // std::f32::consts::FRAC_PI_2

    auto normalize = [](float rad) -> float {
        float v = std::fmod(rad, kPi * 2.0f);
        if (v < 0.0f) v += kPi * 2.0f;
        return v;
    };

    auto vector_angle = [&normalize](float vx, float vy) -> float {
        float rad = std::atan2(vy, vx);
        if (std::isnan(rad)) return 0.0f;
        return normalize(rad);
    };

    float in_a = vector_angle(b.x - a.x, b.y - a.y);
    float out_a = vector_angle(d.x - c.x, d.y - c.y);
    float dd = (out_a - in_a) * 0.5f;

    float angle = in_a + dd;
    if (kFracPi2 < std::abs(dd)) {
        angle -= kPi;
    }

    // `f32::to_degrees` multiplies by the f32 constant
    // 180/π = 57.2957795130823208767981548141051703f (0x42652ee1), which is one
    // ULP above what computing `180.0f / kPi` produces (0x42652ee0).
    constexpr float kRadToDeg = 57.2957795130823208767981548141051703f;
    return normalize(angle) * kRadToDeg;
}

// Port of marker.rs calc_vertex_angles.
std::vector<float> calc_vertex_angles(const std::vector<Segment>& path) {
    std::vector<std::optional<std::pair<Point, Point>>> preceding_end(path.size());
    std::optional<std::pair<Point, Point>> last;
    for (size_t idx = 0; idx < path.size(); ++idx) {
        if (path[idx].kind == Segment::Kind::MoveTo) {
            last.reset();
            continue;
        }
        preceding_end[idx] = last;
        if (auto t = end_tangent(path, idx)) last = *t;
    }

    std::vector<std::optional<std::pair<Point, Point>>> following_start(path.size());
    std::optional<std::pair<Point, Point>> next;
    for (size_t idx = path.size(); idx-- > 0;) {
        if (path[idx].kind == Segment::Kind::MoveTo) {
            next.reset();
            continue;
        }
        following_start[idx] = next;
        if (auto t = start_tangent(path, idx)) next = *t;
    }

    auto start_direction = [&](size_t idx) -> std::optional<std::pair<Point, Point>> {
        if (auto t = start_tangent(path, idx)) return t;
        if (preceding_end[idx]) return preceding_end[idx];
        return following_start[idx];
    };
    auto end_direction = [&](size_t idx) -> std::optional<std::pair<Point, Point>> {
        if (auto t = end_tangent(path, idx)) return t;
        if (following_start[idx]) return following_start[idx];
        return preceding_end[idx];
    };

    std::vector<float> angles(path.size(), 0.0f);
    size_t start = 0;
    while (start < path.size()) {
        size_t end = path.size();
        for (size_t idx = start + 1; idx < path.size(); ++idx) {
            if (path[idx].kind == Segment::Kind::MoveTo) { end = idx; break; }
        }
        bool closed = path[end - 1].kind == Segment::Kind::Close;

        for (size_t idx = start; idx < end; ++idx) {
            std::optional<size_t> preceding;
            std::optional<size_t> following;
            if (closed && (path[idx].kind == Segment::Kind::MoveTo ||
                           path[idx].kind == Segment::Kind::Close)) {
                preceding = end - 1;
                following = start + 1;
            } else {
                if (idx > start) preceding = idx;
                if (idx + 1 < end) following = idx + 1;
            }

            std::optional<std::pair<Point, Point>> incoming;
            std::optional<std::pair<Point, Point>> outgoing;
            if (preceding) incoming = end_direction(*preceding);
            if (following) outgoing = start_direction(*following);

            if (incoming && outgoing) {
                angles[idx] = calc_angle(*incoming, *outgoing);
            } else if (incoming) {
                angles[idx] = calc_angle(*incoming, *incoming);
            } else if (outgoing) {
                angles[idx] = calc_angle(*outgoing, *outgoing);
            } else {
                angles[idx] = 0.0f;
            }
        }

        start = end;
    }

    return angles;
}

// Port of marker.rs draw_markers.
template <typename F>
void draw_markers(const std::vector<Segment>& path, MarkerKind kind, F&& draw_marker) {
    switch (kind) {
        case MarkerKind::Start: {
            if (!path.empty() && path[0].kind == Segment::Kind::MoveTo) {
                draw_marker(path[0].p1, 0);
            }
            break;
        }
        case MarkerKind::Middle: {
            size_t total = path.size() - 1;
            size_t i = 1;
            while (i < total) {
                Point p{};
                switch (path[i].kind) {
                    case Segment::Kind::MoveTo: p = path[i].p1; break;
                    case Segment::Kind::LineTo: p = path[i].p1; break;
                    case Segment::Kind::CubicTo: p = path[i].p3; break;
                    default: ++i; continue;
                }

                draw_marker(p, i);

                ++i;
            }
            break;
        }
        case MarkerKind::End: {
            size_t idx = path.size() - 1;
            const Segment& last = path.back();
            switch (last.kind) {
                case Segment::Kind::LineTo: draw_marker(last.p1, idx); break;
                case Segment::Kind::CubicTo: draw_marker(last.p3, idx); break;
                case Segment::Kind::Close: {
                    Point p = get_subpath_start(path, idx);
                    draw_marker(p, idx);
                    break;
                }
                default: break;
            }
            break;
        }
    }
}

} // namespace

// Port of marker.rs stroke_scale.
static std::optional<float> stroke_scale(const svgtree::Node& path_node,
                                         const svgtree::Node& marker_node,
                                         const converter::State& state) {
    auto units = marker_node.attribute(svgtree::AId::MarkerUnits);
    if (units && *units == "userSpaceOnUse") {
        return 1.0f;
    }
    // Port of SvgNode::resolve_valid_length: NonZeroPositiveF32::new(resolve_length(...)).
    auto width = usvg::parser::style::resolve_valid_length(path_node, svgtree::AId::StrokeWidth,
                                                           state, 1.0f);
    if (!width) return std::nullopt;
    return width->get();
}

// Port of marker.rs resolve.
static bool resolve(const svgtree::Node& shape_node, const tiny_skia_path::Path& path,
                    const svgtree::Node& marker_node, MarkerKind marker_kind,
                    const converter::State& state, converter::Cache& cache, Group& parent) {
    auto scale_opt = stroke_scale(shape_node, marker_node, state);
    if (!scale_opt) return false;
    float stroke_scale_f = *scale_opt;

    auto r_opt = convert_rect(marker_node, state);
    if (!r_opt) return false;
    tiny_skia_path::NonZeroRect r = *r_opt;

    // Port of SvgNode::parse_viewbox.
    tiny_skia_path::Transform view_box_ts = tiny_skia_path::Transform::identity();
    {
        std::optional<tiny_skia_path::NonZeroRect> vb;
        if (auto a = marker_node.attribute(svgtree::AId::ViewBox)) {
            auto parsed = svgtypes::viewbox_from_str(*a);
            if (auto v = std::get_if<svgtypes::ViewBox>(&parsed)) {
                vb = tiny_skia_path::NonZeroRect::from_xywh(
                    static_cast<float>(v->x), static_cast<float>(v->y),
                    static_cast<float>(v->w), static_cast<float>(v->h));
            }
        }
        if (vb) {
            usvg::ViewBox viewBox;
            viewBox.rect = *vb;
            if (auto pa = marker_node.attribute(svgtree::AId::PreserveAspectRatio)) {
                auto ar = svgtypes::aspect_ratio_from_str(*pa);
                if (ar.is_ok()) viewBox.aspect = ar.unwrap();
            }
            view_box_ts = viewBox.to_transform(r.size());
        }
    }

    bool has_overflow = false;
    {
        auto overflow = marker_node.attribute(svgtree::AId::Overflow);
        // `overflow` is `hidden` by default.
        has_overflow = !overflow || *overflow == "hidden" || *overflow == "scroll";
    }

    std::shared_ptr<ClipPath> clip_path;
    if (has_overflow) {
        auto inverted = view_box_ts.invert();
        if (!inverted) return false;
        tiny_skia_path::NonZeroRect clip_rect = r.size().to_non_zero_rect(0.0f, 0.0f);
        auto transformed = clip_rect.transform(*inverted);
        if (!transformed) return false;

        clip_path = std::make_shared<ClipPath>();
        clip_path->id = cache.gen_clip_path_id();
        clip_path->root = std::make_shared<Group>(); // Port of ClipPath::empty

        tiny_skia_path::PathBuilder builder;
        builder.push_rect(transformed->to_rect());
        auto tp = builder.finish();
        if (!tp) return false;

        auto path_node = std::make_shared<Path>(Path::new_simple(
            std::make_shared<tiny_skia_path::Path>(std::move(*tp))));
        path_node->fill = Fill{};

        clip_path->root->children.push_back(Node{path_node});
    }

    // TODO: avoid allocation
    std::vector<Segment> segments;
    segments.reserve(path.len());
    Point prev = Point::zero();
    Point prev_move = Point::zero();
    for (auto seg = path.segments(); std::optional<tiny_skia_path::PathSegment> s = seg.next();) {
        switch (s->kind) {
            case tiny_skia_path::PathSegment::Kind::MoveTo: {
                segments.push_back(Segment::MoveTo(s->p1));
                prev = s->p1;
                prev_move = s->p1;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::LineTo: {
                segments.push_back(Segment::LineTo(s->p1));
                prev = s->p1;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::QuadTo: {
                auto [q1, q2, qp] = quad_to_curve(prev, s->p1, s->p2);
                segments.push_back(Segment::CubicTo(q1, q2, qp));
                prev = qp;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::CubicTo: {
                segments.push_back(Segment::CubicTo(s->p1, s->p2, s->p3));
                prev = s->p3;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::Close: {
                segments.push_back(Segment::Close());
                prev = prev_move;
                break;
            }
        }
    }

    MarkerOrientation orientation = convert_orientation(marker_node);
    std::vector<float> vertex_angles;
    switch (orientation.kind) {
        case MarkerOrientationKind::Auto:
        case MarkerOrientationKind::AutoStartReverse:
            vertex_angles = calc_vertex_angles(segments);
            break;
        case MarkerOrientationKind::Angle:
            break;
    }

    auto draw_marker = [&](Point p, size_t idx) {
        tiny_skia_path::Transform ts = tiny_skia_path::Transform::from_translate(p.x, p.y);

        float angle = 0.0f;
        switch (orientation.kind) {
            case MarkerOrientationKind::AutoStartReverse:
                if (idx == 0) {
                    angle = std::fmod(vertex_angles[idx] + 180.0f, 360.0f);
                } else {
                    angle = vertex_angles[idx];
                }
                break;
            case MarkerOrientationKind::Auto:
                angle = vertex_angles[idx];
                break;
            case MarkerOrientationKind::Angle:
                angle = orientation.angle;
                break;
        }

        // Port of ApproxEqUlps for f32: approx_zero_ulps(4).
        if (!usvg::approx_zero_ulps(angle, 4)) {
            ts = ts.pre_rotate(angle);
        }

        auto [sx, sy] = view_box_ts.get_scale();
        ts = ts.pre_scale(sx * stroke_scale_f, sy * stroke_scale_f);
        ts = ts.pre_translate(-r.x(), -r.y());

        // TODO: do not create a group when no clipPath
        auto g = std::make_shared<Group>();
        g->transform = ts;
        g->abs_transform = parent.abs_transform.pre_concat(ts);
        g->clip_path = clip_path;

        converter::State marker_state = state;
        marker_state.inside_marker = true;
        converter::convert_children(marker_node, marker_state, cache, *g);

        if (g->has_children()) {
            parent.children.push_back(Node{g});
        }
    };

    draw_markers(segments, marker_kind, draw_marker);

    return true;
}

// Port of marker.rs marker::convert.
void convert(const svgtree::Node& node, const tiny_skia_path::Path& path,
             const converter::State& state, converter::Cache& cache, Group& parent) {
    const std::pair<svgtree::AId, MarkerKind> list[] = {
        {svgtree::AId::MarkerStart, MarkerKind::Start},
        {svgtree::AId::MarkerMid, MarkerKind::Middle},
        {svgtree::AId::MarkerEnd, MarkerKind::End},
    };

    for (const auto& [aid, kind] : list) {
        svgtree::Node marker;
        if (svgtree::Node link = find_attribute_node(node, aid); !link.is_null()) {
            if (link.has_tag_name(svgtree::EId::Marker)) {
                marker = link;
            }
        }

        if (!marker.is_null()) {
            resolve(node, path, marker, kind, state, cache, parent);
        }
    }
}

} // namespace usvg::parser::marker
