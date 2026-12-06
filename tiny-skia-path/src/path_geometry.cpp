#include "path_geometry.hpp"
#include "path_builder.hpp"
#include "scalar.hpp"
#include <cmath>
#include <algorithm>
#include <cassert>

namespace tiny_skia_path::path_geometry {

static inline f32x2 times_2(f32x2 value) { return value + value; }
static inline f32x2 interp(f32x2 v0, f32x2 v1, f32x2 t) { return v0 + (v1 - v0) * t; }

QuadCoeff QuadCoeff::from_points(const Point points[3]) {
    f32x2 c = points[0].to_f32x2();
    f32x2 p1 = points[1].to_f32x2();
    f32x2 p2 = points[2].to_f32x2();
    f32x2 b = times_2(p1 - c);
    f32x2 a = p2 - times_2(p1) + c;
    return QuadCoeff{a, b, c};
}

f32x2 QuadCoeff::eval(f32x2 t) const { return (a * t + b) * t + c; }

CubicCoeff CubicCoeff::from_points(const Point points[4]) {
    f32x2 p0 = points[0].to_f32x2();
    f32x2 p1 = points[1].to_f32x2();
    f32x2 p2 = points[2].to_f32x2();
    f32x2 p3 = points[3].to_f32x2();
    f32x2 three = f32x2::splat(3.0f);
    return CubicCoeff{
        p3 + three * (p1 - p2) - p0,
        three * (p2 - times_2(p1) + p0),
        three * (p1 - p0),
        p0,
    };
}

f32x2 CubicCoeff::eval(f32x2 t) const { return ((a * t + b) * t + c) * t + d; }

void chop_quad_at(const Point src[3], NormalizedF32Exclusive t, Point dst[5]) {
    f32x2 p0 = src[0].to_f32x2();
    f32x2 p1 = src[1].to_f32x2();
    f32x2 p2 = src[2].to_f32x2();
    f32x2 tt = f32x2::splat(t.get());
    f32x2 p01 = interp(p0, p1, tt);
    f32x2 p12 = interp(p1, p2, tt);
    dst[0] = Point::from_f32x2(p0);
    dst[1] = Point::from_f32x2(p01);
    dst[2] = Point::from_f32x2(interp(p01, p12, tt));
    dst[3] = Point::from_f32x2(p12);
    dst[4] = Point::from_f32x2(p2);
}

std::optional<NormalizedF32Exclusive> valid_unit_divide(float numer, float denom) {
    if (numer < 0.0f) { numer = -numer; denom = -denom; }
    if (denom == 0.0f || numer == 0.0f || numer >= denom) return std::nullopt;
    float r = numer / denom;
    return NormalizedF32Exclusive::new_(r);
}

size_t find_unit_quad_roots(float a, float b, float c, NormalizedF32Exclusive roots[3]) {
    if (a == 0.0f) {
        if (auto r = valid_unit_divide(-c, b)) { roots[0] = *r; return 1; }
        return 0;
    }
    double dr = (double)b * (double)b - 4.0 * (double)a * (double)c;
    if (dr < 0.0) return 0;
    dr = std::sqrt(dr);
    float r = (float)dr;
    if (!std::isfinite(r)) return 0;
    float q = (b < 0.0f) ? (-(b - r) / 2.0f) : (-(b + r) / 2.0f);
    size_t roots_offset = 0;
    if (auto rr = valid_unit_divide(q, a)) { roots[roots_offset++] = *rr; }
    if (auto rr = valid_unit_divide(c, q)) { roots[roots_offset++] = *rr; }
    if (roots_offset == 2) {
        if (roots[0].get() > roots[1].get()) std::swap(roots[0], roots[1]);
        else if (roots[0] == roots[1]) roots_offset -= 1;
    }
    return roots_offset;
}

void chop_cubic_at2(const Point src[4], NormalizedF32Exclusive t, Point dst[7]) {
    f32x2 p0 = src[0].to_f32x2();
    f32x2 p1 = src[1].to_f32x2();
    f32x2 p2 = src[2].to_f32x2();
    f32x2 p3 = src[3].to_f32x2();
    f32x2 tt = f32x2::splat(t.get());
    f32x2 ab = interp(p0, p1, tt);
    f32x2 bc = interp(p1, p2, tt);
    f32x2 cd = interp(p2, p3, tt);
    f32x2 abc = interp(ab, bc, tt);
    f32x2 bcd = interp(bc, cd, tt);
    f32x2 abcd = interp(abc, bcd, tt);
    dst[0] = Point::from_f32x2(p0);
    dst[1] = Point::from_f32x2(ab);
    dst[2] = Point::from_f32x2(abc);
    dst[3] = Point::from_f32x2(abcd);
    dst[4] = Point::from_f32x2(bcd);
    dst[5] = Point::from_f32x2(cd);
    dst[6] = Point::from_f32x2(p3);
}

std::optional<NormalizedF32Exclusive> find_quad_extrema(float a, float b, float c) {
    return valid_unit_divide(a - b, a - b - b + c);
}

NormalizedF32 find_quad_max_curvature(const Point src[3]) {
    float ax = src[1].x - src[0].x;
    float ay = src[1].y - src[0].y;
    float bx = src[0].x - src[1].x - src[1].x + src[2].x;
    float by = src[0].y - src[1].y - src[1].y + src[2].y;
    float numer = -(ax * bx + ay * by);
    float denom = bx * bx + by * by;
    if (denom < 0.0f) { numer = -numer; denom = -denom; }
    if (numer <= 0.0f) return *NormalizedF32::new_(0.0f);
    if (numer >= denom) return *NormalizedF32::new_(1.0f);
    float t = numer / denom;
    return NormalizedF32::new_(t).value_or(*NormalizedF32::new_(0.0f));
}

Point eval_quad_at(const Point src[3], NormalizedF32 t) {
    return Point::from_f32x2(QuadCoeff::from_points(src).eval(f32x2::splat(t.get())));
}

Point eval_quad_tangent_at(const Point src[3], NormalizedF32 tol) {
    if ((tol.get() == 0.0f && src[0] == src[1]) || (tol.get() == 1.0f && src[1] == src[2])) {
        return src[2] - src[0];
    }
    f32x2 p0 = src[0].to_f32x2();
    f32x2 p1 = src[1].to_f32x2();
    f32x2 p2 = src[2].to_f32x2();
    f32x2 b = p1 - p0;
    f32x2 a = p2 - p1 - b;
    f32x2 t = a * f32x2::splat(tol.get()) + b;
    return Point::from_f32x2(t + t);
}

static void sort_array3(NormalizedF32 array[3]) {
    if (array[0].get() > array[1].get()) std::swap(array[0], array[1]);
    if (array[1].get() > array[2].get()) std::swap(array[1], array[2]);
    if (array[0].get() > array[1].get()) std::swap(array[0], array[1]);
}

static size_t collapse_duplicates3(NormalizedF32 array[3]) {
    size_t len = 3;
    if (array[1] == array[2]) len = 2;
    if (array[0] == array[1]) len = 1;
    return len;
}

static float scalar_cube_root(float x) { return std::pow(x, 0.3333333f); }

static void formulate_f1_dot_f2(const float src[4], float coeff[4]) {
    float a = src[1] - src[0];
    float b = src[2] - 2.0f * src[1] + src[0];
    float c = src[3] + 3.0f * (src[1] - src[2]) - src[0];
    coeff[0] = c * c;
    coeff[1] = 3.0f * b * c;
    coeff[2] = 2.0f * b * b + c * a;
    coeff[3] = a * b;
}

size_t solve_cubic_poly(const float coeff[4], NormalizedF32 t_values[3]) {
    if (scalar::is_nearly_zero(coeff[0])) {
        TValues tmp_t = new_t_values();
        size_t count = find_unit_quad_roots(coeff[1], coeff[2], coeff[3], tmp_t.values.data());
        for (size_t i = 0; i < count; ++i) t_values[i] = tmp_t.values[i].to_normalized();
        return count;
    }
    assert(coeff[0] != 0.0f);
    float inva = scalar::invert(coeff[0]);
    float a = coeff[1] * inva;
    float b = coeff[2] * inva;
    float c = coeff[3] * inva;
    float q = (a*a - b*3.0f) / 9.0f;
    float r = (2.0f*a*a*a - 9.0f*a*b + 27.0f*c) / 54.0f;
    float q3 = q*q*q;
    float r2_minus_q3 = r*r - q3;
    float adiv3 = a / 3.0f;
    if (r2_minus_q3 < 0.0f) {
        float theta = std::acos(scalar::bound(r / std::sqrt(q3), -1.0f, 1.0f));
        float neg2_root_q = -2.0f * std::sqrt(q);
        t_values[0] = *NormalizedF32::new_(scalar::bound(neg2_root_q * std::cos(theta / 3.0f) - adiv3, 0.0f, 1.0f));
        t_values[1] = *NormalizedF32::new_(scalar::bound(neg2_root_q * std::cos((theta + 2.0f * FLOAT_PI) / 3.0f) - adiv3, 0.0f, 1.0f));
        t_values[2] = *NormalizedF32::new_(scalar::bound(neg2_root_q * std::cos((theta - 2.0f * FLOAT_PI) / 3.0f) - adiv3, 0.0f, 1.0f));
        sort_array3(t_values);
        return collapse_duplicates3(t_values);
    } else {
        float A = std::fabs(r) + std::sqrt(r2_minus_q3);
        A = scalar_cube_root(A);
        if (r > 0.0f) A = -A;
        if (A != 0.0f) A += q / A;
        t_values[0] = *NormalizedF32::new_(scalar::bound(A - adiv3, 0.0f, 1.0f));
        return 1;
    }
}

size_t find_cubic_max_curvature(const Point src[4], NormalizedF32 t_values[3]) {
    float coeff_x[4]; float coeff_y[4];
    const float sx[4] = {src[0].x, src[1].x, src[2].x, src[3].x};
    const float sy[4] = {src[0].y, src[1].y, src[2].y, src[3].y};
    formulate_f1_dot_f2(sx, coeff_x);
    formulate_f1_dot_f2(sy, coeff_y);
    for (int i=0;i<4;++i) coeff_x[i]+=coeff_y[i];
    return solve_cubic_poly(coeff_x, t_values);
}

Point eval_cubic_pos_at(const Point src[4], NormalizedF32 t) {
    return Point::from_f32x2(CubicCoeff::from_points(src).eval(f32x2::splat(t.get())));
}

static Point eval_cubic_derivative(const Point src[4], NormalizedF32 t) {
    f32x2 p0 = src[0].to_f32x2();
    f32x2 p1 = src[1].to_f32x2();
    f32x2 p2 = src[2].to_f32x2();
    f32x2 p3 = src[3].to_f32x2();
    QuadCoeff coeff{ p3 + f32x2::splat(3.0f) * (p1 - p2) - p0, times_2(p2 - times_2(p1) + p0), p1 - p0 };
    return Point::from_f32x2(coeff.eval(f32x2::splat(t.get())));
}

Point eval_cubic_tangent_at(const Point src[4], NormalizedF32 t) {
    if ((t.get() == 0.0f && src[0] == src[1]) || (t.get() == 1.0f && src[2] == src[3])) {
        Point tangent = (t.get() == 0.0f) ? (src[2] - src[0]) : (src[3] - src[1]);
        if (tangent.x == 0.0f && tangent.y == 0.0f) tangent = src[3] - src[0];
        return tangent;
    }
    return eval_cubic_derivative(src, t);
}

size_t find_cubic_extrema(float a, float b, float c, float d, NormalizedF32Exclusive t_values[3]) {
    float aa = d - a + 3.0f * (b - c);
    float bb = 2.0f * (a - b - b + c);
    float cc = b - a;
    return find_unit_quad_roots(aa, bb, cc, t_values);
}

size_t find_cubic_inflections(const Point src[4], NormalizedF32Exclusive t_values[3]) {
    float ax = src[1].x - src[0].x;
    float ay = src[1].y - src[0].y;
    float bx = src[2].x - 2.0f * src[1].x + src[0].x;
    float by = src[2].y - 2.0f * src[1].y + src[0].y;
    float cx = src[3].x + 3.0f * (src[1].x - src[2].x) - src[0].x;
    float cy = src[3].y + 3.0f * (src[1].y - src[2].y) - src[0].y;
    return find_unit_quad_roots(bx*cy - by*cx, ax*cy - ay*cx, ax*by - ay*bx, t_values);
}

static bool on_same_side(const Point src[4], size_t test_index, size_t line_index) {
    Point origin = src[line_index];
    Point line = src[line_index + 1] - origin;
    float crosses[2] = {0.0f, 0.0f};
    for (int index = 0; index < 2; ++index) {
        Point test_line = src[test_index + index] - origin;
        crosses[index] = line.cross(test_line);
    }
    return crosses[0] * crosses[1] >= 0.0f;
}

static float calc_cubic_precision(const Point src[4]) {
    return (src[1].distance_to_sqd(src[0]) + src[2].distance_to_sqd(src[1]) + src[3].distance_to_sqd(src[2])) * 1e-8f;
}

std::optional<NormalizedF32Exclusive> find_cubic_cusp(const Point src[4]) {
    if (src[0] == src[1]) return std::nullopt;
    if (src[2] == src[3]) return std::nullopt;
    if (on_same_side(src, 0, 2) || on_same_side(src, 2, 0)) return std::nullopt;
    NormalizedF32 t_values[3] = {*NormalizedF32::new_(0.0f), *NormalizedF32::new_(0.0f), *NormalizedF32::new_(0.0f)};
    size_t count = find_cubic_max_curvature(src, t_values);
    for (size_t i = 0; i < count; ++i) {
        float t = t_values[i].get();
        if (0.0f >= t || t >= 1.0f) continue;
        Point d_pt = eval_cubic_derivative(src, t_values[i]);
        float d_pt_magnitude = d_pt.length_sqd();
        float precision = calc_cubic_precision(src);
        if (d_pt_magnitude < precision) return NormalizedF32Exclusive::new_bounded(t);
    }
    return std::nullopt;
}

Conic Conic::new_(Point pt0, Point pt1, Point pt2, float weight) { return Conic{{pt0, pt1, pt2}, weight}; }
Conic Conic::from_points(const Point pts[3], float weight) { return Conic{{pts[0], pts[1], pts[2]}, weight}; }

std::optional<uint8_t> Conic::compute_quad_pow2(float tolerance) const {
    if (tolerance < 0.0f || !std::isfinite(tolerance)) return std::nullopt;
    if (!points[0].is_finite() || !points[1].is_finite() || !points[2].is_finite()) return std::nullopt;
    constexpr size_t MAX_CONIC_TO_QUAD_POW2 = 4;
    float a = weight - 1.0f;
    float k = a / (4.0f * (2.0f + a));
    float x = k * (points[0].x - 2.0f * points[1].x + points[2].x);
    float y = k * (points[0].y - 2.0f * points[1].y + points[2].y);
    float error = std::sqrt(x*x + y*y);
    uint8_t pow2 = 0;
    for (size_t i = 0; i < MAX_CONIC_TO_QUAD_POW2; ++i) {
        if (error <= tolerance) break;
        error *= 0.25f;
        pow2 += 1;
    }
    return (uint8_t)std::max<uint8_t>(pow2, 1);
}

static float subdivide_weight_value(float w) { return std::sqrt(0.5f + w * 0.5f); }

std::pair<Conic, Conic> Conic::chop() const {
    f32x2 scale = f32x2::splat(scalar::invert(1.0f + weight));
    float new_w = subdivide_weight_value(weight);
    f32x2 p0 = points[0].to_f32x2();
    f32x2 p1 = points[1].to_f32x2();
    f32x2 p2 = points[2].to_f32x2();
    f32x2 ww = f32x2::splat(weight);
    f32x2 wp1 = ww * p1;
    f32x2 m = (p0 + times_2(wp1) + p2) * scale * f32x2::splat(0.5f);
    Point m_pt = Point::from_f32x2(m);
    if (!m_pt.is_finite()) {
        double w_d = (double)weight;
        double w_2 = w_d * 2.0;
        double scale_half = 1.0 / (1.0 + w_d) * 0.5;
        m_pt.x = (float)(((double)points[0].x + w_2 * (double)points[1].x + (double)points[2].x) * scale_half);
        m_pt.y = (float)(((double)points[0].y + w_2 * (double)points[1].y + (double)points[2].y) * scale_half);
    }
    return {
        Conic{{points[0], Point::from_f32x2((p0 + wp1) * scale), m_pt}, new_w},
        Conic{{m_pt, Point::from_f32x2((wp1 + p2) * scale), points[2]}, new_w}
    };
}

static bool between(float a, float b, float c) { return (a - b) * (c - b) <= 0.0f; }

static Point* subdivide(const Conic& src, Point* pts, uint8_t level) {
    if (level == 0) {
        pts[0] = src.points[1];
        pts[1] = src.points[2];
        return pts + 2;
    } else {
        auto dst = src.chop();
        float start_y = src.points[0].y;
        float end_y = src.points[2].y;
        if (between(start_y, src.points[1].y, end_y)) {
            float mid_y = dst.first.points[2].y;
            if (!between(start_y, mid_y, end_y)) {
                float closer_y = (std::fabs(mid_y - start_y) < std::fabs(mid_y - end_y)) ? start_y : end_y;
                dst.first.points[2].y = closer_y;
                dst.second.points[0].y = closer_y;
            }
            if (!between(start_y, dst.first.points[1].y, dst.first.points[2].y)) dst.first.points[1].y = start_y;
            if (!between(dst.second.points[0].y, dst.second.points[1].y, end_y)) dst.second.points[1].y = end_y;
        }
        level -= 1;
        pts = subdivide(dst.first, pts, level);
        return subdivide(dst.second, pts, level);
    }
}

uint8_t Conic::chop_into_quads_pow2(uint8_t pow2, Point points_out[]) const {
    assert(pow2 < 5);
    points_out[0] = points[0];
    subdivide(*this, &points_out[1], pow2);
    uint8_t quad_count = 1u << pow2;
    size_t pt_count = 2u * quad_count + 1u;
    bool any_non_finite = false;
    for (size_t i = 0; i < pt_count; ++i) if (!points_out[i].is_finite()) { any_non_finite = true; break; }
    if (any_non_finite) {
        for (size_t i = 1; i < pt_count - 1; ++i) points_out[i] = points[1];
    }
    return 1u << pow2;
}

std::optional<size_t> Conic::build_unit_arc(Point u_start, Point u_stop, PathDirection dir, Transform user_transform, Conic dst[5]) {
    float x = u_start.dot(u_stop);
    float y = u_start.cross(u_stop);
    float abs_y = std::fabs(y);
    if (abs_y <= SCALAR_NEARLY_ZERO && x > 0.0f && ((y >= 0.0f && dir == PathDirection::CW) || (y <= 0.0f && dir == PathDirection::CCW))) {
        return std::nullopt;
    }
    if (dir == PathDirection::CCW) y = -y;
    size_t quadrant = 0;
    if (y == 0.0f) { quadrant = 2; assert((x + 1.0f) <= SCALAR_NEARLY_ZERO); }
    else if (x == 0.0f) { assert(std::fabs(abs_y - 1.0f) <= SCALAR_NEARLY_ZERO); quadrant = (y > 0.0f) ? 1 : 3; }
    else { if (y < 0.0f) quadrant += 2; if ((x < 0.0f) != (y < 0.0f)) quadrant += 1; }

    Point quadrant_points[8] = {
        Point::from_xy(1,0), Point::from_xy(1,1), Point::from_xy(0,1), Point::from_xy(-1,1),
        Point::from_xy(-1,0), Point::from_xy(-1,-1), Point::from_xy(0,-1), Point::from_xy(1,-1),
    };
    const float QUADRANT_WEIGHT = SCALAR_ROOT_2_OVER_2;
    size_t conic_count = quadrant;
    for (size_t i = 0; i < conic_count; ++i) {
        dst[i] = from_points(&quadrant_points[i*2], QUADRANT_WEIGHT);
    }
    Point final_pt = Point::from_xy(x, y);
    Point last_q = quadrant_points[quadrant * 2];
    float dot = last_q.dot(final_pt);
    assert(0.0f <= dot && dot <= 1.0f + SCALAR_NEARLY_ZERO);
    if (dot < 1.0f) {
        Point off_curve = Point::from_xy(last_q.x + x, last_q.y + y);
        float cos_theta_over_2 = std::sqrt((1.0f + dot) / 2.0f);
        off_curve.set_length(scalar::invert(cos_theta_over_2));
        if (!last_q.almost_equal(off_curve)) {
            dst[conic_count] = Conic{{last_q, off_curve, final_pt}, cos_theta_over_2};
            conic_count += 1;
        }
    }
    Transform transform = Transform::from_sin_cos(u_start.y, u_start.x);
    if (dir == PathDirection::CCW) transform = transform.pre_scale(1.0f, -1.0f);
    transform = transform.post_concat(user_transform);
    for (size_t i = 0; i < conic_count; ++i) transform.map_points(dst[i].points, 3);
    if (conic_count == 0) return std::nullopt;
    return conic_count;
}

std::optional<AutoConicToQuads> AutoConicToQuads::compute(Point pt0, Point pt1, Point pt2, float weight) {
    Conic conic = Conic::new_(pt0, pt1, pt2, weight);
    auto pow2 = conic.compute_quad_pow2(0.25f);
    if (!pow2) return std::nullopt;
    AutoConicToQuads out;
    for (int i=0;i<64;++i) out.points[i] = Point::zero();
    out.len = conic.chop_into_quads_pow2(*pow2, out.points);
    return out;
}

} // namespace tiny_skia_path::path_geometry
