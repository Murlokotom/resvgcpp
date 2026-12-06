// Port of tiny-skia/src/path64/line_cubic_intersections.rs

#include "line_cubic_intersections.hpp"

namespace tiny_skia::path64::line_cubic_intersections {

size_t horizontal_intersect(const cubic64::Cubic64& cubic, double axis_intercept, double roots[3]) {
    auto slice = cubic.as_f64_slice();
    auto c = cubic64::coefficients(&slice[1]);
    c.d -= axis_intercept;
    size_t count = cubic64::roots_valid_t(c.a, c.b, c.c, c.d, roots);
    size_t index = 0;
    while (index < count) {
        auto calc_pt = cubic.point_at_t(roots[index]);
        if (!approximately_equal(calc_pt.y, axis_intercept)) {
            double extreme_ts[6] = {0};
            size_t extrema = cubic64::find_extrema(&slice[1], extreme_ts);
            count = cubic.search_roots(extrema, axis_intercept, SearchAxis::Y, extreme_ts, roots);
            break;
        }
        index += 1;
    }
    return count;
}

size_t vertical_intersect(const cubic64::Cubic64& cubic, double axis_intercept, double roots[3]) {
    auto slice = cubic.as_f64_slice();
    auto c = cubic64::coefficients(slice.data());
    c.d -= axis_intercept;
    size_t count = cubic64::roots_valid_t(c.a, c.b, c.c, c.d, roots);
    size_t index = 0;
    while (index < count) {
        auto calc_pt = cubic.point_at_t(roots[index]);
        if (!approximately_equal(calc_pt.x, axis_intercept)) {
            double extreme_ts[6] = {0};
            size_t extrema = cubic64::find_extrema(slice.data(), extreme_ts);
            count = cubic.search_roots(extrema, axis_intercept, SearchAxis::X, extreme_ts, roots);
            break;
        }
        index += 1;
    }
    return count;
}

} // namespace tiny_skia::path64::line_cubic_intersections



