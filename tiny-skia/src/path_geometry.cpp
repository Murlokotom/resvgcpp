#include "path_geometry.hpp"
#include "path64/cubic64.hpp"
#include "path64/line_cubic_intersections.hpp"
#include "path64/point64.hpp"
#include <cmath>
#include <algorithm>
#include <cassert>

namespace tiny_skia::path_geometry {

using tiny_skia_path::path_geometry::valid_unit_divide;

static bool is_not_monotonic(float a, float b, float c) {
    float ab = a - b;
    float bc = b - c;
    if (ab < 0.0f) bc = -bc;
    return ab == 0.0f || bc < 0.0f;
}

size_t chop_quad_at_x_extrema(const Point src[3], Point dst[5]) {
    float a = src[0].x;
    float b = src[1].x;
    float c = src[2].x;
    if (is_not_monotonic(a, b, c)) {
        auto t_value = valid_unit_divide(a - b, a - b - b + c);
        if (t_value) {
            chop_quad_at(src, *t_value, dst);
            dst[1].x = dst[2].x;
            dst[3].x = dst[2].x;
            return 1;
        }
        b = (std::abs(a - b) < std::abs(b - c)) ? a : c;
    }
    dst[0] = Point::from_xy(a, src[0].y);
    dst[1] = Point::from_xy(b, src[1].y);
    dst[2] = Point::from_xy(c, src[2].y);
    return 0;
}

size_t chop_quad_at_y_extrema(const Point src[3], Point dst[5]) {
    float a = src[0].y;
    float b = src[1].y;
    float c = src[2].y;
    if (is_not_monotonic(a, b, c)) {
        auto t_value = valid_unit_divide(a - b, a - b - b + c);
        if (t_value) {
            chop_quad_at(src, *t_value, dst);
            dst[1].y = dst[2].y;
            dst[3].y = dst[2].y;
            return 1;
        }
        b = (std::abs(a - b) < std::abs(b - c)) ? a : c;
    }
    dst[0] = Point::from_xy(src[0].x, a);
    dst[1] = Point::from_xy(src[1].x, b);
    dst[2] = Point::from_xy(src[2].x, c);
    return 0;
}

static size_t find_cubic_extrema_impl(float a, float b, float c, float d, NormalizedF32Exclusive t_values[3]) {
    float na = d - a + 3.0f * (b - c);
    float nb = 2.0f * (a - b - b + c);
    float nc = b - a;
    return find_unit_quad_roots(na, nb, nc, t_values);
}

void chop_cubic_at(const Point src[4], const NormalizedF32Exclusive* t_values, size_t t_len, Point* dst) {
    if (t_len == 0) {
        dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = src[3];
    } else {
        NormalizedF32Exclusive t = t_values[0];
        Point tmp[4];
        const Point* srcp = src;
        size_t dst_offset = 0;
        for (size_t i = 0; i < t_len; ++i) {
            chop_cubic_at2(srcp, t, &dst[dst_offset]);
            if (i == t_len - 1) break;
            dst_offset += 3;
            tmp[0] = dst[dst_offset + 0];
            tmp[1] = dst[dst_offset + 1];
            tmp[2] = dst[dst_offset + 2];
            tmp[3] = dst[dst_offset + 3];
            srcp = tmp;
            auto n = valid_unit_divide(t_values[i + 1].get() - t_values[i].get(), 1.0f - t_values[i].get());
            if (n) {
                t = *n;
            } else {
                dst[dst_offset + 4] = srcp[3];
                dst[dst_offset + 5] = srcp[3];
                dst[dst_offset + 6] = srcp[3];
                break;
            }
        }
    }
}

size_t chop_cubic_at_x_extrema(const Point src[4], Point dst[10]) {
    TValues tv = new_t_values();
    size_t n = find_cubic_extrema_impl(src[0].x, src[1].x, src[2].x, src[3].x, tv.values);
    tv.len_ = n;
    chop_cubic_at(src, tv.values, tv.len_, dst);
    if (!tv.is_empty()) {
        dst[2].x = dst[3].x;
        dst[4].x = dst[3].x;
        if (tv.len() == 2) {
            dst[5].x = dst[6].x;
            dst[7].x = dst[6].x;
        }
    }
    return tv.len();
}

size_t chop_cubic_at_y_extrema(const Point src[4], Point dst[10]) {
    TValues tv = new_t_values();
    size_t n = find_cubic_extrema_impl(src[0].y, src[1].y, src[2].y, src[3].y, tv.values);
    tv.len_ = n;
    chop_cubic_at(src, tv.values, tv.len_, dst);
    if (!tv.is_empty()) {
        dst[2].y = dst[3].y;
        dst[4].y = dst[3].y;
        if (tv.len() == 2) {
            dst[5].y = dst[6].y;
            dst[7].y = dst[6].y;
        }
    }
    return tv.len();
}

size_t chop_cubic_at_max_curvature(const Point src[4], NormalizedF32Exclusive t_values[3], Point* dst) {
    NormalizedF32 roots[3] = {NormalizedF32::ZERO, NormalizedF32::ZERO, NormalizedF32::ZERO};
    size_t roots_n = find_cubic_max_curvature(src, roots);
    size_t count = 0;
    for (size_t i = 0; i < roots_n; ++i) {
        float r = roots[i].get();
        if (0.0f < r && r < 1.0f) {
            t_values[count] = NormalizedF32Exclusive::new_bounded(r);
            count += 1;
        }
    }
    if (count == 0) {
        for (int i=0;i<4;++i) dst[i] = src[i];
    } else {
        chop_cubic_at(src, t_values, count, dst);
    }
    return count + 1;
}

static bool cubic_dchop_at_intercept(const Point src[4], float intercept, bool is_vertical, Point dst[7]) {
    using namespace tiny_skia::path64;
    Point64 pts[4] = {Point64::from_point(src[0]), Point64::from_point(src[1]), Point64::from_point(src[2]), Point64::from_point(src[3])};
    cubic64::Cubic64 cubic(pts);
    double roots[3] = {0,0,0};
    size_t count = is_vertical
        ? line_cubic_intersections::vertical_intersect(cubic, static_cast<double>(intercept), roots)
        : line_cubic_intersections::horizontal_intersect(cubic, static_cast<double>(intercept), roots);
    if (count > 0) {
        auto pair = cubic.chop_at(roots[0]);
        for (int i = 0; i < 7; ++i) dst[i] = pair.points[i].to_point();
        return true;
    }
    return false;
}

bool chop_mono_cubic_at_x(const Point src[4], float x, Point dst[7]) { return cubic_dchop_at_intercept(src, x, true, dst); }
bool chop_mono_cubic_at_y(const Point src[4], float y, Point dst[7]) { return cubic_dchop_at_intercept(src, y, false, dst); }

} // namespace tiny_skia::path_geometry

