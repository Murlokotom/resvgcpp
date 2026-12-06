// Port of resvg/crates/usvg/src/parser/shapes.rs

#include "parser/shapes.hpp"
#include "kurbo/src/lib.hpp"

#include <cmath>
#include <functional>

#include "length.hpp"
#include "points.hpp"
#include "svgtypes/src/path.hpp"
#include "svgtypes/src/number.hpp"
#include "tiny-skia-path/src/floating_point.hpp"
#include "tiny-skia-path/src/path_builder.hpp"
#include "tiny-skia-path/src/rect.hpp"
#include "tiny-skia-path/src/transform.hpp"
#include "parser/units.hpp"

namespace usvg::parser::shapes {

namespace {

bool is_valid_length(float v) {
    // crate::IsValidLength: f32::is_valid_length -> v.is_finite() && v > 0.0
    return std::isfinite(v) && v > 0.0f;
}

// kurbo::QuadBez::raise(): converts a quadratic bezier to an equivalent cubic.
// P0, P3 unchanged; P1 = P0 + 2/3*(P1-P0); P2 = P3 + 2/3*(P1-P3).
struct CubicPts { double p0x, p0y, p1x, p1y, p2x, p2y, p3x, p3y; };
// Bridges the legacy `CubicPts` helper to the equivalence-verified `kurbo` port,
// so `path_length` uses exactly the same `arclen` the Rust baseline does.
kurbo::CubicBez kurbo_cubic(const CubicPts& c) {
    return kurbo::CubicBez::new_(kurbo::Point::new_(c.p0x, c.p0y),
                                 kurbo::Point::new_(c.p1x, c.p1y),
                                 kurbo::Point::new_(c.p2x, c.p2y),
                                 kurbo::Point::new_(c.p3x, c.p3y));
}

CubicPts quad_raise(double p0x, double p0y, double p1x, double p1y, double p2x, double p2y) {
    CubicPts c;
    c.p0x = p0x; c.p0y = p0y;
    c.p1x = p0x + (p1x - p0x) * (2.0 / 3.0);
    c.p1y = p0y + (p1y - p0y) * (2.0 / 3.0);
    c.p2x = p2x + (p1x - p2x) * (2.0 / 3.0);
    c.p2y = p2y + (p1y - p2y) * (2.0 / 3.0);
    c.p3x = p2x; c.p3y = p2y;
    return c;
}

// Port of kurbo::CubicBez::arclen (approx, tolerance in kurbo units).
// Uses Gauss-Legendre 5th-order quadrature of the derivative magnitude, refined
// via subdivision until segments converge, matching kurbo's arclen approach.
// Port of shapes.rs PathBuilderExt::arc_to via kurbo Arc::from_svg_arc.
// svgtypes::path.cpp already ports this exact algorithm (arc_from_svg_arc +
// arc_to_cubic_beziers with tolerance 0.1); replicate here to keep the module 1:1.
constexpr double KPI = 3.14159265358979323846;

struct SvgArc {
    double from_x, from_y, to_x, to_y;
    double rx, ry, x_rotation;
    bool large_arc, sweep;
};

struct ArcParams {
    double cx, cy, rx, ry, start_angle, sweep_angle, x_rotation;
};

bool svg_arc_is_straight(const SvgArc& a) {
    return std::abs(a.rx) <= 1e-5 || std::abs(a.ry) <= 1e-5 || (a.from_x == a.to_x && a.from_y == a.to_y);
}

std::optional<ArcParams> arc_from_svg_arc(const SvgArc& arc) {
    if (svg_arc_is_straight(arc)) return std::nullopt;

    double rx = std::abs(arc.rx);
    double ry = std::abs(arc.ry);

    double xr = std::fmod(arc.x_rotation, 2.0 * KPI);
    double sin_phi = std::sin(xr), cos_phi = std::cos(xr);
    double hd_x = (arc.from_x - arc.to_x) * 0.5;
    double hd_y = (arc.from_y - arc.to_y) * 0.5;
    double hs_x = (arc.from_x + arc.to_x) * 0.5;
    double hs_y = (arc.from_y + arc.to_y) * 0.5;

    // F6.5.1
    double p_x = cos_phi * hd_x + sin_phi * hd_y;
    double p_y = -sin_phi * hd_x + cos_phi * hd_y;

    // F6.6.2
    double rf = p_x * p_x / (rx * rx) + p_y * p_y / (ry * ry);
    if (rf > 1.0) {
        double scale = std::sqrt(rf);
        rx *= scale;
        ry *= scale;
    }

    double rxry = rx * ry;
    double rxpy = rx * p_y;
    double rypx = ry * p_x;
    double sum_of_sq = rxpy * rxpy + rypx * rypx;
    if (sum_of_sq == 0.0) return std::nullopt;

    // F6.5.2
    double sign_coe = (arc.large_arc == arc.sweep) ? -1.0 : 1.0;
    double coe = sign_coe * std::sqrt(std::abs((rxry * rxry - sum_of_sq) / sum_of_sq));
    double transformed_cx = coe * rxpy / ry;
    double transformed_cy = -coe * rypx / rx;

    // F6.5.3
    double center_x = cos_phi * transformed_cx - sin_phi * transformed_cy + hs_x;
    double center_y = sin_phi * transformed_cx + cos_phi * transformed_cy + hs_y;

    double start_vx = (p_x - transformed_cx) / rx;
    double start_vy = (p_y - transformed_cy) / ry;
    double end_vx = (-p_x - transformed_cx) / rx;
    double end_vy = (-p_y - transformed_cy) / ry;

    double start_angle = std::atan2(start_vy, start_vx);
    double sweep_angle = std::fmod(std::atan2(end_vy, end_vx) - start_angle, 2.0 * KPI);
    if (arc.sweep && sweep_angle < 0.0) sweep_angle += 2.0 * KPI;
    else if (!arc.sweep && sweep_angle > 0.0) sweep_angle -= 2.0 * KPI;

    return ArcParams{center_x, center_y, rx, ry, start_angle, sweep_angle, arc.x_rotation};
}

std::pair<double, double> rotate_pt(double x, double y, double angle) {
    double s = std::sin(angle), c = std::cos(angle);
    return {x * c - y * s, x * s + y * c};
}

std::pair<double, double> sample_ellipse(double rx, double ry, double x_rot, double angle) {
    double s = std::sin(angle), c = std::cos(angle);
    double u = rx * c, v = ry * s;
    return rotate_pt(u, v, x_rot);
}

void arc_to_cubic_beziers(const ArcParams& a, double tolerance,
                          const std::function<void(double, double, double, double, double, double)>& cb) {
    // Subdivision count from kurbo's `Arc::append_iter`: `n_err` is the
    // tolerance estimate, clamped to at least 4, and `n` is the number of
    // cubics that span the sweep.
    double sign = (a.sweep_angle >= 0.0) ? 1.0 : -1.0;
    double scaled_err = std::max(a.rx, a.ry) / tolerance;
    double n_err = std::pow(1.1163 * scaled_err, 1.0 / 6.0);
    if (n_err < 3.999999) n_err = 3.999999;
    double n_d = std::ceil(n_err * std::abs(a.sweep_angle) * (1.0 / (2.0 * KPI)));
    if (n_d < 1.0) n_d = 1.0;
    size_t n = static_cast<size_t>(n_d);

    double angle_step = a.sweep_angle / static_cast<double>(n);
    // Control-point arm length for a cubic that approximates `angle_step`.
    double arm_len = (4.0 / 3.0) * std::tan(std::abs(0.25 * angle_step)) * sign;

    // Port of kurbo ArcAppendIter::next:
    //   p1 = p0 + arm_len * sample_ellipse(angle0 + FRAC_PI_2)
    //   p3 = sample_ellipse(angle1)
    //   p2 = p3 - arm_len * sample_ellipse(angle1 + FRAC_PI_2)
    double angle0 = a.start_angle;
    auto [p0x, p0y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle0);
    for (size_t i = 0; i < n; ++i) {
        double angle1 = angle0 + angle_step;
        auto [e1x, e1y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle0 + KPI / 2.0);
        double p1x = p0x + arm_len * e1x;
        double p1y = p0y + arm_len * e1y;
        auto [p3x, p3y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle1);
        auto [e2x, e2y] = sample_ellipse(a.rx, a.ry, a.x_rotation, angle1 + KPI / 2.0);
        double p2x = p3x - arm_len * e2x;
        double p2y = p3y - arm_len * e2y;

        cb(a.cx + p1x, a.cy + p1y, a.cx + p2x, a.cy + p2y, a.cx + p3x, a.cy + p3y);

        angle0 = angle1;
        p0x = p3x; p0y = p3y;
    }
}

void arc_to(tiny_skia_path::PathBuilder& builder,
            double rx, double ry, double x_axis_rotation,
            bool large_arc, bool sweep, double x, double y) {
    auto prev_opt = builder.last_point();
    if (!prev_opt) return;
    const tiny_skia_path::Point prev = *prev_opt;

    SvgArc svg_arc{
        static_cast<double>(prev.x), static_cast<double>(prev.y),
        x, y, rx, ry,
        x_axis_rotation * KPI / 180.0, large_arc, sweep};

    auto arc = arc_from_svg_arc(svg_arc);
    if (arc) {
        arc_to_cubic_beziers(*arc, 0.1, [&](double p1x, double p1y, double p2x, double p2y, double px, double py) {
            builder.cubic_to(
                static_cast<float>(p1x), static_cast<float>(p1y),
                static_cast<float>(p2x), static_cast<float>(p2y),
                static_cast<float>(px), static_cast<float>(py));
        });
    } else {
        builder.line_to(static_cast<float>(x), static_cast<float>(y));
    }
}

std::pair<float, float> resolve_rx_ry(const svgtree::Node& node, const converter::State& state) {
    auto rx_attr = node.attribute(svgtree::AId::Rx);
    auto ry_attr = node.attribute(svgtree::AId::Ry);

    std::optional<svgtypes::Length> rx_opt;
    std::optional<svgtypes::Length> ry_opt;
    if (rx_attr) {
        auto l = svgtypes::length_from_str(*rx_attr);
        if (l.is_ok()) rx_opt = l.unwrap();
    }
    if (ry_attr) {
        auto l = svgtypes::length_from_str(*ry_attr);
        if (l.is_ok()) ry_opt = l.unwrap();
    }

    // Remove negative values first.
    if (rx_opt && std::signbit(rx_opt->number)) rx_opt = std::nullopt;
    if (ry_opt && std::signbit(ry_opt->number)) ry_opt = std::nullopt;

    // Resolve.
    if (!rx_opt && !ry_opt) return {0.0f, 0.0f};
    if (rx_opt && !ry_opt) {
        float rx = units::convert_user_length(*rx_opt, node, svgtree::AId::Rx, state);
        return {rx, rx};
    }
    if (!rx_opt && ry_opt) {
        float ry = units::convert_user_length(*ry_opt, node, svgtree::AId::Ry, state);
        return {ry, ry};
    }
    float rx = units::convert_user_length(*rx_opt, node, svgtree::AId::Rx, state);
    float ry = units::convert_user_length(*ry_opt, node, svgtree::AId::Ry, state);
    return {rx, ry};
}

float convert_user_length_attr(const svgtree::Node& node, svgtree::AId aid, const converter::State& state) {
    auto a = node.attribute(aid);
    if (!a) return 0.0f; // Length::zero() default
    auto l = svgtypes::length_from_str(*a);
    if (!l.is_ok()) return 0.0f;
    return units::convert_user_length(l.unwrap(), node, aid, state);
}

std::optional<tiny_skia_path::PathBuilder> points_to_path(const svgtree::Node& node, const char* eid) {
    tiny_skia_path::PathBuilder builder;
    auto points = node.attribute(svgtree::AId::Points);
    if (points) {
        svgtypes::PointsParser parser(*points);
        while (auto pt = parser.next()) {
            if (builder.is_empty()) {
                builder.move_to(static_cast<float>(pt->first), static_cast<float>(pt->second));
            } else {
                builder.line_to(static_cast<float>(pt->first), static_cast<float>(pt->second));
            }
        }
    } else {
        // log::warn in Rust
        (void)eid;
        return std::nullopt;
    }

    // 'polyline' and 'polygon' elements must contain at least 2 points.
    if (builder.len() < 2) {
        return std::nullopt;
    }

    return builder;
}

std::shared_ptr<tiny_skia_path::Path> finish_to_path(tiny_skia_path::PathBuilder builder) {
    auto p = std::move(builder).finish();
    if (!p) return nullptr;
    return std::make_shared<tiny_skia_path::Path>(std::move(*p));
}

std::shared_ptr<tiny_skia_path::Path> convert_rect(const svgtree::Node& node, const converter::State& state);
std::shared_ptr<tiny_skia_path::Path> convert_circle(const svgtree::Node& node, const converter::State& state);
std::shared_ptr<tiny_skia_path::Path> convert_ellipse(const svgtree::Node& node, const converter::State& state);
std::shared_ptr<tiny_skia_path::Path> convert_line(const svgtree::Node& node, const converter::State& state);

} // namespace

std::shared_ptr<tiny_skia_path::Path> convert(const svgtree::Node& node, const converter::State& state) {
    auto tag = node.tag_name();
    if (!tag) return nullptr;

    switch (*tag) {
        case svgtree::EId::Rect: return convert_rect(node, state);
        case svgtree::EId::Circle: return convert_circle(node, state);
        case svgtree::EId::Ellipse: return convert_ellipse(node, state);
        case svgtree::EId::Line: return convert_line(node, state);
        case svgtree::EId::Polyline: {
            auto builder = points_to_path(node, "Polyline");
            if (!builder) return nullptr;
            return finish_to_path(std::move(*builder));
        }
        case svgtree::EId::Polygon: {
            auto builder = points_to_path(node, "Polygon");
            if (!builder) return nullptr;
            builder->close();
            return finish_to_path(std::move(*builder));
        }
        case svgtree::EId::Path: return convert_path(node);
        default: return nullptr;
    }
}

std::shared_ptr<tiny_skia_path::Path> convert_path(const svgtree::Node& node) {
    auto value = node.attribute(svgtree::AId::D);
    if (!value) return nullptr;
    return convert_path_data(*value);
}

std::shared_ptr<tiny_skia_path::Path> convert_path_data(std::string_view value) {
    tiny_skia_path::PathBuilder builder;
    svgtypes::SimplifyingPathParser parser(value);
    while (auto seg = parser.next()) {
        if (seg->is_err()) {
            // log::warn in Rust; stop parsing on error
            break;
        }
        const auto& s = seg->unwrap();
        switch (s.kind) {
            case svgtypes::SimplePathSegment::Kind::MoveTo:
                builder.move_to(static_cast<float>(s.x), static_cast<float>(s.y));
                break;
            case svgtypes::SimplePathSegment::Kind::LineTo:
                builder.line_to(static_cast<float>(s.x), static_cast<float>(s.y));
                break;
            case svgtypes::SimplePathSegment::Kind::Quadratic:
                builder.quad_to(static_cast<float>(s.x1), static_cast<float>(s.y1),
                                static_cast<float>(s.x), static_cast<float>(s.y));
                break;
            case svgtypes::SimplePathSegment::Kind::CurveTo:
                builder.cubic_to(static_cast<float>(s.x1), static_cast<float>(s.y1),
                                 static_cast<float>(s.x2), static_cast<float>(s.y2),
                                 static_cast<float>(s.x), static_cast<float>(s.y));
                break;
            case svgtypes::SimplePathSegment::Kind::ClosePath:
                builder.close();
                break;
        }
    }

    auto p = builder.finish();
    if (!p) return nullptr;
    return std::make_shared<tiny_skia_path::Path>(std::move(*p));
}

std::optional<float> author_path_length(const svgtree::Node& node) {
    auto a = node.attribute(svgtree::AId::PathLength);
    if (!a) return std::nullopt;
    // Port of `attribute::<f32>`: FromValue for f32 is
    // `svgtypes::Number::from_str(value)`, so trailing garbage is rejected.
    auto n = svgtypes::Number::from_str(*a);
    if (!n.is_ok()) return std::nullopt;
    float length = static_cast<float>(n.unwrap().value);
    if (!std::isfinite(length) || length < 0.0f) return std::nullopt;
    return length;
}

double path_length(const tiny_skia_path::Path& path) {
    if (path.points().empty()) return 0.0;
    float prev_mx = path.points()[0].x;
    float prev_my = path.points()[0].y;
    float prev_x = prev_mx;
    float prev_y = prev_my;

    auto create_curve_from_line = [](float px, float py, float x, float y) {
        // Port of the Rust closure exactly: the endpoints are converted to f64
        // first, then `kurbo::Line::eval` runs in f64. Doing the lerp in f32 (as
        // the initial port did) changes the arclength enough to move a textPath
        // startOffset.
        const double x0 = double(px);
        const double y0 = double(py);
        const double x1 = double(x);
        const double y1 = double(y);
        CubicPts c;
        c.p0x = float(x0); c.p0y = float(y0);
        c.p3x = float(x1); c.p3y = float(y1);
        c.p1x = float(x0 + (x1 - x0) * 0.33);
        c.p1y = float(y0 + (y1 - y0) * 0.33);
        c.p2x = float(x0 + (x1 - x0) * 0.66);
        c.p2y = float(y0 + (y1 - y0) * 0.66);
        return c;
    };

    double length = 0.0;
    tiny_skia_path::PathSegmentsIter segs = path.segments();
    while (auto seg_opt = segs.next()) {
        const tiny_skia_path::PathSegment& seg = *seg_opt;
        switch (seg.kind) {
            case tiny_skia_path::PathSegment::Kind::MoveTo:
                // `PathSegment::MoveTo(p)` carries the point in `p1`, not `p3`.
                prev_mx = seg.p1.x; prev_my = seg.p1.y;
                prev_x = seg.p1.x;  prev_y = seg.p1.y;
                break;
            case tiny_skia_path::PathSegment::Kind::LineTo: {
                // `PathSegment::LineTo(p)` likewise carries the endpoint in `p1`.
                const CubicPts c = create_curve_from_line(prev_x, prev_y, seg.p1.x, seg.p1.y);
                length += kurbo_cubic(c).arclen(0.5);
                prev_x = seg.p1.x; prev_y = seg.p1.y;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::QuadTo: {
                // Rust raises the `QuadBez` through kurbo, then asks the
                // resulting `CubicBez` for its arclength.
                const kurbo::QuadBez quad =
                    kurbo::QuadBez::new_(kurbo::Point::new_(double(prev_x), double(prev_y)),
                                         kurbo::Point::new_(double(seg.p1.x), double(seg.p1.y)),
                                         kurbo::Point::new_(double(seg.p2.x), double(seg.p2.y)));
                length += quad.raise().arclen(0.5);
                prev_x = seg.p2.x; prev_y = seg.p2.y;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::CubicTo: {
                const kurbo::CubicBez bez =
                    kurbo::CubicBez::new_(kurbo::Point::new_(double(prev_x), double(prev_y)),
                                          kurbo::Point::new_(double(seg.p1.x), double(seg.p1.y)),
                                          kurbo::Point::new_(double(seg.p2.x), double(seg.p2.y)),
                                          kurbo::Point::new_(double(seg.p3.x), double(seg.p3.y)));
                length += bez.arclen(0.5);
                prev_x = seg.p3.x; prev_y = seg.p3.y;
                break;
            }
            case tiny_skia_path::PathSegment::Kind::Close: {
                const CubicPts c = create_curve_from_line(prev_x, prev_y, prev_mx, prev_my);
                length += kurbo_cubic(c).arclen(0.5);
                prev_x = prev_mx; prev_y = prev_my;
                break;
            }
        }
    }

    return length;
}

namespace {

std::shared_ptr<tiny_skia_path::Path> convert_rect(const svgtree::Node& node, const converter::State& state) {
    // 'width' and 'height' attributes must be positive and non-zero.
    float width = convert_user_length_attr(node, svgtree::AId::Width, state);
    float height = convert_user_length_attr(node, svgtree::AId::Height, state);
    if (!is_valid_length(width)) return nullptr;   // log::warn in Rust
    if (!is_valid_length(height)) return nullptr;  // log::warn in Rust

    float x = convert_user_length_attr(node, svgtree::AId::X, state);
    float y = convert_user_length_attr(node, svgtree::AId::Y, state);

    auto [rx_in, ry_in] = resolve_rx_ry(node, state);
    float rx = rx_in;
    float ry = ry_in;

    // Clamp rx/ry to the half of the width/height.
    // Should be done only after resolving.
    if (rx > width / 2.0f) rx = width / 2.0f;
    if (ry > height / 2.0f) ry = height / 2.0f;

    // Conversion according to https://www.w3.org/TR/SVG11/shapes.html#RectElement
    std::optional<tiny_skia_path::Path> path;
    if (usvg::approx_zero_ulps(rx, 4)) {
        auto r = tiny_skia_path::Rect::from_xywh(x, y, width, height);
        if (!r) return nullptr;
        path = tiny_skia_path::PathBuilder::from_rect(*r);
    } else {
        tiny_skia_path::PathBuilder builder;
        builder.move_to(x + rx, y);

        builder.line_to(x + width - rx, y);
        arc_to(builder, rx, ry, 0.0, false, true, x + width, y + ry);

        builder.line_to(x + width, y + height - ry);
        arc_to(builder, rx, ry, 0.0, false, true, x + width - rx, y + height);

        builder.line_to(x + rx, y + height);
        arc_to(builder, rx, ry, 0.0, false, true, x, y + height - ry);

        builder.line_to(x, y + ry);
        arc_to(builder, rx, ry, 0.0, false, true, x + rx, y);

        builder.close();
        path = std::move(builder).finish();
        if (!path) return nullptr;
    }

    return std::make_shared<tiny_skia_path::Path>(std::move(*path));
}

std::shared_ptr<tiny_skia_path::Path> convert_line(const svgtree::Node& node, const converter::State& state) {
    float x1 = convert_user_length_attr(node, svgtree::AId::X1, state);
    float y1 = convert_user_length_attr(node, svgtree::AId::Y1, state);
    float x2 = convert_user_length_attr(node, svgtree::AId::X2, state);
    float y2 = convert_user_length_attr(node, svgtree::AId::Y2, state);

    tiny_skia_path::PathBuilder builder;
    builder.move_to(x1, y1);
    builder.line_to(x2, y2);
    return finish_to_path(std::move(builder));
}

std::shared_ptr<tiny_skia_path::Path> convert_circle(const svgtree::Node& node, const converter::State& state) {
    float cx = convert_user_length_attr(node, svgtree::AId::Cx, state);
    float cy = convert_user_length_attr(node, svgtree::AId::Cy, state);
    float r = convert_user_length_attr(node, svgtree::AId::R, state);

    if (!is_valid_length(r)) return nullptr; // log::warn in Rust

    // ellipse_to_path
    tiny_skia_path::PathBuilder builder;
    builder.move_to(cx + r, cy);
    arc_to(builder, r, r, 0.0, false, true, cx, cy + r);
    arc_to(builder, r, r, 0.0, false, true, cx - r, cy);
    arc_to(builder, r, r, 0.0, false, true, cx, cy - r);
    arc_to(builder, r, r, 0.0, false, true, cx + r, cy);
    builder.close();
    return finish_to_path(std::move(builder));
}

std::shared_ptr<tiny_skia_path::Path> convert_ellipse(const svgtree::Node& node, const converter::State& state) {
    float cx = convert_user_length_attr(node, svgtree::AId::Cx, state);
    float cy = convert_user_length_attr(node, svgtree::AId::Cy, state);
    auto [rx, ry] = resolve_rx_ry(node, state);

    if (!is_valid_length(rx)) return nullptr; // log::warn in Rust
    if (!is_valid_length(ry)) return nullptr; // log::warn in Rust

    // ellipse_to_path
    tiny_skia_path::PathBuilder builder;
    builder.move_to(cx + rx, cy);
    arc_to(builder, rx, ry, 0.0, false, true, cx, cy + ry);
    arc_to(builder, rx, ry, 0.0, false, true, cx - rx, cy);
    arc_to(builder, rx, ry, 0.0, false, true, cx, cy - ry);
    arc_to(builder, rx, ry, 0.0, false, true, cx + rx, cy);
    builder.close();
    return finish_to_path(std::move(builder));
}

} // namespace

} // namespace usvg::parser::shapes
