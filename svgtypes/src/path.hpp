// Port of svgtypes/src/path.rs

#pragma once

#include "error.hpp"
#include "stream.hpp"
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace svgtypes {

struct PathSegment {
    enum class Kind {
        MoveTo,
        LineTo,
        HorizontalLineTo,
        VerticalLineTo,
        CurveTo,
        SmoothCurveTo,
        Quadratic,
        SmoothQuadratic,
        EllipticalArc,
        ClosePath,
    };

    Kind kind = Kind::MoveTo;
    bool abs = true;
    double x = 0, y = 0;
    double x1 = 0, y1 = 0;
    double x2 = 0, y2 = 0;
    double rx = 0, ry = 0;
    double x_axis_rotation = 0;
    bool large_arc = false;
    bool sweep = false;

    static PathSegment move_to(bool abs, double x, double y) { PathSegment s; s.kind=Kind::MoveTo; s.abs=abs; s.x=x; s.y=y; return s; }
    static PathSegment line_to(bool abs, double x, double y) { PathSegment s; s.kind=Kind::LineTo; s.abs=abs; s.x=x; s.y=y; return s; }
    static PathSegment horizontal_line_to(bool abs, double x) { PathSegment s; s.kind=Kind::HorizontalLineTo; s.abs=abs; s.x=x; return s; }
    static PathSegment vertical_line_to(bool abs, double y) { PathSegment s; s.kind=Kind::VerticalLineTo; s.abs=abs; s.y=y; return s; }
    static PathSegment curve_to(bool abs, double x1, double y1, double x2, double y2, double x, double y) {
        PathSegment s; s.kind=Kind::CurveTo; s.abs=abs; s.x1=x1; s.y1=y1; s.x2=x2; s.y2=y2; s.x=x; s.y=y; return s;
    }
    static PathSegment smooth_curve_to(bool abs, double x2, double y2, double x, double y) {
        PathSegment s; s.kind=Kind::SmoothCurveTo; s.abs=abs; s.x2=x2; s.y2=y2; s.x=x; s.y=y; return s;
    }
    static PathSegment quadratic(bool abs, double x1, double y1, double x, double y) {
        PathSegment s; s.kind=Kind::Quadratic; s.abs=abs; s.x1=x1; s.y1=y1; s.x=x; s.y=y; return s;
    }
    static PathSegment smooth_quadratic(bool abs, double x, double y) {
        PathSegment s; s.kind=Kind::SmoothQuadratic; s.abs=abs; s.x=x; s.y=y; return s;
    }
    static PathSegment elliptical_arc(bool abs, double rx, double ry, double x_axis_rotation, bool large_arc, bool sweep, double x, double y) {
        PathSegment s; s.kind=Kind::EllipticalArc; s.abs=abs; s.rx=rx; s.ry=ry; s.x_axis_rotation=x_axis_rotation; s.large_arc=large_arc; s.sweep=sweep; s.x=x; s.y=y; return s;
    }
    static PathSegment close_path(bool abs) { PathSegment s; s.kind=Kind::ClosePath; s.abs=abs; return s; }

    bool is_abs() const { return abs; }
    uint8_t command() const;
    bool operator==(const PathSegment&) const = default;
};

struct PathParser {
    Stream stream;
    std::optional<uint8_t> prev_cmd;

    explicit PathParser(std::string_view v) : stream(v), prev_cmd(std::nullopt) {}
    std::optional<Result<PathSegment>> next();
};

struct SimplePathSegment {
    enum class Kind { MoveTo, LineTo, CurveTo, Quadratic, ClosePath };
    Kind kind = Kind::MoveTo;
    double x = 0, y = 0;
    double x1 = 0, y1 = 0;
    double x2 = 0, y2 = 0;

    static SimplePathSegment move_to(double x, double y) { SimplePathSegment s; s.kind=Kind::MoveTo; s.x=x; s.y=y; return s; }
    static SimplePathSegment line_to(double x, double y) { SimplePathSegment s; s.kind=Kind::LineTo; s.x=x; s.y=y; return s; }
    static SimplePathSegment curve_to(double x1, double y1, double x2, double y2, double x, double y) {
        SimplePathSegment s; s.kind=Kind::CurveTo; s.x1=x1; s.y1=y1; s.x2=x2; s.y2=y2; s.x=x; s.y=y; return s;
    }
    static SimplePathSegment quadratic(double x1, double y1, double x, double y) {
        SimplePathSegment s; s.kind=Kind::Quadratic; s.x1=x1; s.y1=y1; s.x=x; s.y=y; return s;
    }
    static SimplePathSegment close_path() { SimplePathSegment s; s.kind=Kind::ClosePath; return s; }

    bool operator==(const SimplePathSegment&) const = default;
};

struct SimplifyingPathParser {
    PathParser parser;

    double prev_mx = 0.0;
    double prev_my = 0.0;
    double prev_tx = 0.0;
    double prev_ty = 0.0;
    double prev_x = 0.0;
    double prev_y = 0.0;

    PathSegment prev_seg = PathSegment::move_to(true, 0.0, 0.0);
    std::optional<SimplePathSegment> prev_simple_seg;
    std::vector<SimplePathSegment> buffer;

    explicit SimplifyingPathParser(std::string_view v) : parser(v) {}
    std::optional<Result<SimplePathSegment>> next();
};

} // namespace svgtypes
