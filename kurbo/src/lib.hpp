// Port of kurbo-0.13.1, restricted to what usvg's text-on-path code uses.
//
// `text/layout.rs::collect_normals` builds a `Line`, `QuadBez.raise()` or
// `CubicBez` per path segment and asks each for `arclen`, `inv_arclen`, `eval`
// and `deriv().eval()`; `create_curve_from_line` also uses `Line::eval` and
// `Vec2::atan2`. That is the whole surface ported here.
//
// Arithmetic is `f64` throughout, as in kurbo: the arc-length quadrature and the
// IPT solver are numerically sensitive, so this is not interchangeable with a
// `f32` transcription.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace kurbo {

/// Port of `Point`.
struct Point {
    double x = 0.0;
    double y = 0.0;

    static constexpr Point new_(double x, double y) { return Point{x, y}; }

    /// Port of `Point::to_vec2`.
    constexpr struct Vec2 to_vec2() const;
    /// Port of `Point::midpoint`.
    constexpr Point midpoint(const Point& other) const {
        return Point{0.5 * (x + other.x), 0.5 * (y + other.y)};
    }

    Point operator+(const Vec2& v) const;
    Point operator-(const Vec2& v) const;
    Vec2 operator-(const Point& other) const;
};

/// Port of `Vec2`.
struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    static constexpr Vec2 new_(double x, double y) { return Vec2{x, y}; }

    /// Port of `Vec2::hypot`.
    double hypot() const { return std::hypot(x, y); }
    /// Port of `Vec2::hypot2`.
    constexpr double hypot2() const { return x * x + y * y; }
    /// Port of `Vec2::atan2`.
    double atan2() const { return std::atan2(y, x); }
    /// Port of `Vec2::to_point`.
    constexpr Point to_point() const { return Point{x, y}; }

    Vec2 operator+(const Vec2& o) const { return Vec2{x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return Vec2{x - o.x, y - o.y}; }
    Vec2 operator*(double s) const { return Vec2{x * s, y * s}; }
};

inline Vec2 operator*(double s, const Vec2& v) { return v * s; }

inline constexpr Vec2 Point::to_vec2() const { return Vec2{x, y}; }
inline Point Point::operator+(const Vec2& v) const { return Point{x + v.x, y + v.y}; }
inline Point Point::operator-(const Vec2& v) const { return Point{x - v.x, y - v.y}; }
inline Vec2 Point::operator-(const Point& other) const {
    return Vec2{x - other.x, y - other.y};
}

/// Port of `Line`.
struct Line {
    Point p0;
    Point p1;

    static Line new_(Point p0, Point p1) { return Line{p0, p1}; }
    /// Port of `ParamCurve::eval` for `Line`: `Point::lerp`, which is
    /// `self + t (other - self)` in the vector domain.
    Point eval(double t) const { return (p0.to_vec2() + (p1.to_vec2() - p0.to_vec2()) * t).to_point(); }
    /// Port of `Line::deriv` (constant).
    Vec2 deriv() const { return p1 - p0; }
};

/// Port of `QuadBez`.
struct QuadBez {
    Point p0;
    Point p1;
    Point p2;

    static QuadBez new_(Point p0, Point p1, Point p2) { return QuadBez{p0, p1, p2}; }

    /// Port of `QuadBez::eval`, with kurbo's exact nesting so the rounding
    /// matches: `p0 mt^2 + (p1 (mt 2) + p2 t) t`.
    Point eval(double t) const {
        const double mt = 1.0 - t;
        const Vec2 v = p0.to_vec2() * (mt * mt) + (p1.to_vec2() * (mt * 2.0) + p2.to_vec2() * t) * t;
        return v.to_point();
    }
    /// Port of `QuadBez::deriv`, which returns a `Line`.
    ///
    /// kurbo's `QuadBez::deriv` is `Line::new(2(p1-p0), 2(p2-p1))`, and
    /// `CubicBez::subsegment` calls `d.eval(t).to_vec2()` on it, i.e. the
    /// `Line::eval` lerp of those two vectors.
    Line deriv() const;
    /// `d.eval(t).to_vec2()` for this quad's derivative line.
    Vec2 deriv_at(double t) const;
    /// Port of `QuadBez::raise`: the exact cubic with the same geometry.
    struct CubicBez raise() const;
};

/// Port of `CubicBez`.
struct CubicBez {
    Point p0;
    Point p1;
    Point p2;
    Point p3;

    static CubicBez new_(Point p0, Point p1, Point p2, Point p3) {
        return CubicBez{p0, p1, p2, p3};
    }

    /// Port of `CubicBez::eval`, with kurbo's exact nesting so the rounding
    /// matches: `p0 mt^3 + (p1 (mt^2 3) + (p2 (mt 3) + p3 t) t) t`.
    Point eval(double t) const {
        const double mt = 1.0 - t;
        const Vec2 v = p0.to_vec2() * (mt * mt * mt) +
                       (p1.to_vec2() * (mt * mt * 3.0) +
                        (p2.to_vec2() * (mt * 3.0) + p3.to_vec2() * t) * t) *
                           t;
        return v.to_point();
    }
    /// Port of `CubicBez::deriv`, which returns a `QuadBez` of vectors.
    ///
    /// kurbo builds the control points as `(3 (p1 - p0)).to_point()`; the points
    /// are then only ever used through `eval`/`deriv`, so the port stores them as
    /// `Point`s carrying the vector components, as kurbo does.
    QuadBez deriv() const {
        auto scale = [](Vec2 v) { return (v * 3.0).to_point(); };
        return QuadBez::new_(scale(p1 - p0), scale(p2 - p1), scale(p3 - p2));
    }
    /// Port of `ParamCurve::subdivide` (de Casteljau at 0.5).
    std::pair<CubicBez, CubicBez> subdivide() const;
    /// Port of `CubicBez::subsegment` for `[t0, t1]`.
    CubicBez subsegment(double t0, double t1) const;
    /// Port of `ParamCurveArclen::arclen`.
    double arclen(double accuracy) const;
    /// Port of `ParamCurveArclen::inv_arclen`.
    double inv_arclen(double arclen, double accuracy) const;
};

inline CubicBez QuadBez::raise() const {
    // Port of `QuadBez::raise`: `p0 + (2/3)(p1 - p0)`, `p2 + (2/3)(p1 - p2)`.
    return CubicBez::new_(p0, p0 + (p1 - p0) * (2.0 / 3.0),
                          p2 + (p1 - p2) * (2.0 / 3.0), p2);
}

/// Port of `common::solve_itp` (ITP root finding).
double solve_itp(double (*f)(double, void*), void* ctx, double a, double b, double epsilon,
                 size_t n0, double k1, double ya, double yb);

} // namespace kurbo
