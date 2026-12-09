#include "cubic64.hpp"
#include "quad64.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>

namespace tiny_skia::path64::cubic64 {

static constexpr double PI = 3.141592653589793;

static int cmp_f64(const double& a, const double& b) {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

static void interp_cubic_coords_x(const Point64 src[4], double t, Point64 dst[7]) {
    double ab = interp(src[0].x, src[1].x, t);
    double bc = interp(src[1].x, src[2].x, t);
    double cd = interp(src[2].x, src[3].x, t);
    double abc = interp(ab, bc, t);
    double bcd = interp(bc, cd, t);
    double abcd = interp(abc, bcd, t);
    dst[0].x = src[0].x; dst[1].x = ab; dst[2].x = abc; dst[3].x = abcd; dst[4].x = bcd; dst[5].x = cd; dst[6].x = src[3].x;
}

static void interp_cubic_coords_y(const Point64 src[4], double t, Point64 dst[7]) {
    double ab = interp(src[0].y, src[1].y, t);
    double bc = interp(src[1].y, src[2].y, t);
    double cd = interp(src[2].y, src[3].y, t);
    double abc = interp(ab, bc, t);
    double bcd = interp(bc, cd, t);
    double abcd = interp(abc, bcd, t);
    dst[0].y = src[0].y; dst[1].y = ab; dst[2].y = abc; dst[3].y = abcd; dst[4].y = bcd; dst[5].y = cd; dst[6].y = src[3].y;
}

std::array<double, POINT_COUNT * 2> Cubic64::as_f64_slice() const {
    return {points[0].x, points[0].y, points[1].x, points[1].y, points[2].x, points[2].y, points[3].x, points[3].y};
}

Point64 Cubic64::point_at_t(double t) const {
    if (t == 0.0) return points[0];
    if (t == 1.0) return points[3];
    double one_t = 1.0 - t;
    double one_t2 = one_t * one_t;
    double a = one_t2 * one_t;
    double b = 3.0 * one_t2 * t;
    double t2 = t * t;
    double c = 3.0 * one_t * t2;
    double d = t2 * t;
    return Point64::from_xy(
        a * points[0].x + b * points[1].x + c * points[2].x + d * points[3].x,
        a * points[0].y + b * points[1].y + c * points[2].y + d * points[3].y);
}

size_t Cubic64::find_inflections(double* t_values) const {
    double ax = points[1].x - points[0].x;
    double ay = points[1].y - points[0].y;
    double bx = points[2].x - 2.0 * points[1].x + points[0].x;
    double by = points[2].y - 2.0 * points[1].y + points[0].y;
    double cx = points[3].x + 3.0 * (points[1].x - points[2].x) - points[0].x;
    double cy = points[3].y + 3.0 * (points[1].y - points[2].y) - points[0].y;
    return quad64::roots_valid_t(bx * cy - by * cx, ax * cy - ay * cx, ax * by - ay * bx, t_values);
}

double Cubic64::binary_search(double min, double max, double axis_intercept, SearchAxis x_axis) const {
    double t = (min + max) / 2.0;
    double step = (t - min) / 2.0;
    Point64 cubic_at_t = point_at_t(t);
    double calc_pos = cubic_at_t.axis_coord(x_axis);
    double calc_dist = calc_pos - axis_intercept;
    for (;;) {
        double prior_t = std::max(min, t - step);
        Point64 less_pt = point_at_t(prior_t);
        if (approximately_equal_half(less_pt.x, cubic_at_t.x) && approximately_equal_half(less_pt.y, cubic_at_t.y)) {
            return -1.0;
        }
        double less_dist = less_pt.axis_coord(x_axis) - axis_intercept;
        double last_step = step;
        step /= 2.0;
        bool ok = (calc_dist > 0.0) ? (calc_dist > less_dist) : (calc_dist < less_dist);
        if (ok) {
            t = prior_t;
        } else {
            double next_t = t + last_step;
            if (next_t > max) return -1.0;
            Point64 more_pt = point_at_t(next_t);
            if (approximately_equal_half(more_pt.x, cubic_at_t.x) && approximately_equal_half(more_pt.y, cubic_at_t.y)) {
                return -1.0;
            }
            double more_dist = more_pt.axis_coord(x_axis) - axis_intercept;
            bool ok2 = (calc_dist > 0.0) ? (calc_dist <= more_dist) : (calc_dist >= more_dist);
            if (ok2) {
                continue;
            }
            t = next_t;
        }
        Point64 test_at_t = point_at_t(t);
        cubic_at_t = test_at_t;
        calc_pos = cubic_at_t.axis_coord(x_axis);
        calc_dist = calc_pos - axis_intercept;
        if (approximately_equal(calc_pos, axis_intercept)) break;
    }
    return t;
}

size_t Cubic64::search_roots(size_t extrema, double axis_intercept, SearchAxis x_axis, double extreme_ts[6], double* valid_roots) const {
    extrema += find_inflections(&extreme_ts[extrema]);
    extreme_ts[extrema] = 0.0;
    extrema += 1;
    extreme_ts[extrema] = 1.0;
    assert(extrema < 6);
    // Port of `extreme_ts[0..extrema].sort_by(cmp_f64)`: the exclusive end is
    // `extrema`, so the trailing 1.0 is not part of the sort either.
    std::sort(extreme_ts, extreme_ts + extrema, [](const double& a, const double& b) {
        return cmp_f64(a, b) < 0;
    });
    size_t valid_count = 0;
    size_t index = 0;
    while (index < extrema) {
        double minv = extreme_ts[index];
        index += 1;
        double maxv = extreme_ts[index];
        if (minv == maxv) continue;
        double new_t = binary_search(minv, maxv, axis_intercept, x_axis);
        if (new_t >= 0.0) {
            if (valid_count >= 3) return 0;
            valid_roots[valid_count] = new_t;
            valid_count += 1;
        }
    }
    return valid_count;
}

Cubic64Pair Cubic64::chop_at(double t) const {
    Cubic64Pair dst;
    if (t == 0.5) {
        dst.points[0] = points[0];
        dst.points[1].x = (points[0].x + points[1].x) / 2.0;
        dst.points[1].y = (points[0].y + points[1].y) / 2.0;
        dst.points[2].x = (points[0].x + 2.0 * points[1].x + points[2].x) / 4.0;
        dst.points[2].y = (points[0].y + 2.0 * points[1].y + points[2].y) / 4.0;
        dst.points[3].x = (points[0].x + 3.0 * (points[1].x + points[2].x) + points[3].x) / 8.0;
        dst.points[3].y = (points[0].y + 3.0 * (points[1].y + points[2].y) + points[3].y) / 8.0;
        dst.points[4].x = (points[1].x + 2.0 * points[2].x + points[3].x) / 4.0;
        dst.points[4].y = (points[1].y + 2.0 * points[2].y + points[3].y) / 4.0;
        dst.points[5].x = (points[2].x + points[3].x) / 2.0;
        dst.points[5].y = (points[2].y + points[3].y) / 2.0;
        dst.points[6] = points[3];
    } else {
        interp_cubic_coords_x(points, t, dst.points);
        interp_cubic_coords_y(points, t, dst.points);
    }
    return dst;
}

Coefficients coefficients(const double* src) {
    double a = src[6];
    double b = src[4] * 3.0;
    double c = src[2] * 3.0;
    double d = src[0];
    a -= d - c + b;
    b += 3.0 * d - 2.0 * c;
    c -= 3.0 * d;
    return {a,b,c,d};
}

static size_t roots_real(double a, double b, double c, double d, double s[3]);

size_t roots_valid_t(double a, double b, double c, double d, double t[3]) {
    double s[3] = {0,0,0};
    size_t real_roots = roots_real(a, b, c, d, s);
    size_t found_roots = quad64::push_valid_ts(s, real_roots, t);
    for (size_t index = 0; index < real_roots; ++index) {
        double t_value = s[index];
        if (!approximately_one_or_less(t_value) && between(t_value, 1.0, 1.00005)) {
            bool has1 = false;
            for (size_t idx2=0; idx2<found_roots; ++idx2) if (approximately_equal(t[idx2], 1.0)) { has1=true; break; }
            if (has1) continue;
            assert(found_roots < 3);
            t[found_roots++] = 1.0;
        } else if (!approximately_zero_or_more(t_value) && between(t_value, -0.00005, 0.0)) {
            bool has0 = false;
            for (size_t idx2=0; idx2<found_roots; ++idx2) if (approximately_equal(t[idx2], 0.0)) { has0=true; break; }
            if (has0) continue;
            assert(found_roots < 3);
            t[found_roots++] = 0.0;
        }
    }
    return found_roots;
}

static size_t roots_real(double A, double B, double C, double D, double s[3]) {
    if (approximately_zero(A) && approximately_zero_when_compared_to(A,B) && approximately_zero_when_compared_to(A,C) && approximately_zero_when_compared_to(A,D)) {
        return quad64::roots_real(B, C, D, s);
    }
    if (approximately_zero_when_compared_to(D,A) && approximately_zero_when_compared_to(D,B) && approximately_zero_when_compared_to(D,C)) {
        size_t num = quad64::roots_real(A,B,C,s);
        for (size_t i=0;i<num;++i) if (approximately_zero(s[i])) return num;
        s[num++] = 0.0;
        return num;
    }
    if (approximately_zero(A+B+C+D)) {
        size_t num = quad64::roots_real(A, A+B, -D, s);
        for (size_t i=0;i<num;++i) if (almost_dequal_ulps(s[i], 1.0)) return num;
        s[num++] = 1.0;
        return num;
    }

    double inv_a = 1.0 / A;
    double a = B * inv_a;
    double b = C * inv_a;
    double c = D * inv_a;

    double a2 = a * a;
    double q = (a2 - b * 3.0) / 9.0;
    double r = (2.0 * a2 * a - 9.0 * a * b + 27.0 * c) / 54.0;
    double r2 = r * r;
    double q3 = q * q * q;
    double r2_minus_q3 = r2 - q3;
    double adiv3 = a / 3.0;
    size_t offset = 0;
    if (r2_minus_q3 < 0.0) {
        double theta = std::acos(bound(r / std::sqrt(q3), -1.0, 1.0));
        double neg2_root_q = -2.0 * std::sqrt(q);

        double rr = neg2_root_q * std::cos(theta / 3.0) - adiv3;
        s[offset++] = rr;
        rr = neg2_root_q * std::cos((theta + 2.0 * PI) / 3.0) - adiv3;
        if (!almost_dequal_ulps(s[0], rr)) s[offset++] = rr;
        rr = neg2_root_q * std::cos((theta - 2.0 * PI) / 3.0) - adiv3;
        if (!almost_dequal_ulps(s[0], rr) && (offset == 1 || !almost_dequal_ulps(s[1], rr))) s[offset++] = rr;
    } else {
        double sqrt_r2_minus_q3 = std::sqrt(r2_minus_q3);
        double aa = std::abs(r) + sqrt_r2_minus_q3;
        aa = cube_root(aa);
        if (r > 0.0) aa = -aa;
        if (aa != 0.0) aa += q / aa;
        double r2v = aa - adiv3;
        s[offset++] = r2v;
        if (almost_dequal_ulps(r2v, q3)) {
            r2v = -aa / 2.0 - adiv3;
            if (!almost_dequal_ulps(s[0], r2v)) s[offset++] = r2v;
        }
    }
    return offset;
}

size_t find_extrema(const double* src, double* t_values) {
    double a = src[0];
    double b = src[2];
    double c = src[4];
    double d = src[6];
    double a2 = d - a + 3.0 * (b - c);
    double b2 = 2.0 * (a - b - b + c);
    double c2 = b - a;
    return quad64::roots_valid_t(a2, b2, c2, t_values);
}

} // namespace tiny_skia::path64::cubic64

