// Port of tiny-skia-path/src/path_geometry.rs

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <cstdint>
#include "lib.hpp"
#include "floating_point.hpp"
#include "f32x2_t.hpp"
#include "transform.hpp"

#include "path_builder.hpp"

namespace tiny_skia_path {
namespace path_geometry {

struct QuadCoeff {
    f32x2 a{};
    f32x2 b{};
    f32x2 c{};

    static QuadCoeff from_points(const Point points[3]);
    f32x2 eval(f32x2 t) const;
};

struct CubicCoeff {
    f32x2 a{};
    f32x2 b{};
    f32x2 c{};
    f32x2 d{};

    static CubicCoeff from_points(const Point points[4]);
    f32x2 eval(f32x2 t) const;
};

using TValuesArray = std::array<NormalizedF32Exclusive, 3>;

struct TValues {
    std::array<NormalizedF32Exclusive, 3> values = {NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY()};
    size_t len = 0;
};

inline TValues new_t_values() { return TValues{}; }

void chop_quad_at(const Point src[3], NormalizedF32Exclusive t, Point dst[5]);

size_t find_unit_quad_roots(float a, float b, float c, NormalizedF32Exclusive roots[3]);

void chop_cubic_at2(const Point src[4], NormalizedF32Exclusive t, Point dst[7]);

std::optional<NormalizedF32Exclusive> find_quad_extrema(float a, float b, float c);

std::optional<NormalizedF32Exclusive> valid_unit_divide(float numer, float denom);

NormalizedF32 find_quad_max_curvature(const Point src[3]);

Point eval_quad_at(const Point src[3], NormalizedF32 t);
Point eval_quad_tangent_at(const Point src[3], NormalizedF32 tol);

size_t find_cubic_max_curvature(const Point src[4], NormalizedF32 t_values[3]);

size_t solve_cubic_poly(const float coeff[4], NormalizedF32 t_values[3]);

Point eval_cubic_pos_at(const Point src[4], NormalizedF32 t);
Point eval_cubic_tangent_at(const Point src[4], NormalizedF32 t);

size_t find_cubic_extrema(float a, float b, float c, float d, NormalizedF32Exclusive t_values[3]);

size_t find_cubic_inflections(const Point src[4], NormalizedF32Exclusive t_values[3]);

std::optional<NormalizedF32Exclusive> find_cubic_cusp(const Point src[4]);

struct Conic {
    Point points[3]{};
    float weight = 0.0f;

    static Conic new_(Point pt0, Point pt1, Point pt2, float weight);
    static Conic from_points(const Point points[3], float weight);
    std::optional<uint8_t> compute_quad_pow2(float tolerance) const;
    uint8_t chop_into_quads_pow2(uint8_t pow2, Point points[]) const;
    std::pair<Conic, Conic> chop() const;
    static std::optional<size_t> build_unit_arc(Point u_start, Point u_stop, PathDirection dir, Transform user_transform, Conic dst[5]);
};

struct AutoConicToQuads {
    Point points[64]{};
    uint8_t len = 0;
    static std::optional<AutoConicToQuads> compute(Point pt0, Point pt1, Point pt2, float weight);
};

inline size_t find_cubic_extrema(float a, float b, float c, float d, TValues& t_values) {
    size_t n = find_cubic_extrema(a, b, c, d, t_values.values.data());
    t_values.len = n;
    return n;
}

} // namespace path_geometry
} // namespace tiny_skia_path
