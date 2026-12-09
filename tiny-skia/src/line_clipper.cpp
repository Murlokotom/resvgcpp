#include "line_clipper.hpp"
#include "scalar.hpp"
#include <cassert>
#include <cmath>
#include <utility>
#include <algorithm>

namespace tiny_skia::line_clipper {

// Used only by the `assert`s below, which NDEBUG removes, so it must be marked.
[[maybe_unused]] static bool is_between_unsorted(float value, float limit0, float limit1) {    if (limit0 < limit1) return limit0 <= value && value <= limit1;
    return limit1 <= value && value <= limit0;
}

static float pin_unsorted_f32(float value, float limit0, float limit1) {
    if (limit1 < limit0) std::swap(limit0, limit1);
    assert(limit0 <= limit1);
    if (value < limit0) return limit0;
    if (value > limit1) return limit1;
    return value;
}

static float pin_unsorted_f64(double value, double limit0, double limit1) {
    if (limit1 < limit0) std::swap(limit0, limit1);
    assert(limit0 <= limit1);
    if (value < limit0) return limit0;
    if (value > limit1) return limit1;
    return value;
}

static float sect_with_horizontal(const Point src[2], float y) {
    float dy = src[1].y - src[0].y;
    if (tiny_skia_path::scalar::is_nearly_zero(dy)) {
        return tiny_skia_path::scalar::ave(src[0].x, src[1].x);
    } else {
        double x0 = static_cast<double>(src[0].x);
        double y0 = static_cast<double>(src[0].y);
        double x1 = static_cast<double>(src[1].x);
        double y1 = static_cast<double>(src[1].y);
        double result = x0 + (static_cast<double>(y) - y0) * (x1 - x0) / (y1 - y0);
        return static_cast<float>(pin_unsorted_f64(result, x0, x1));
    }
}

static float sect_with_vertical(const Point src[2], float x) {
    float dx = src[1].x - src[0].x;
    if (tiny_skia_path::scalar::is_nearly_zero(dx)) {
        return tiny_skia_path::scalar::ave(src[0].y, src[1].y);
    } else {
        double x0 = static_cast<double>(src[0].x);
        double y0 = static_cast<double>(src[0].y);
        double x1 = static_cast<double>(src[1].x);
        double y1 = static_cast<double>(src[1].y);
        double result = y0 + (static_cast<double>(x) - x0) * (y1 - y0) / (x1 - x0);
        return static_cast<float>(result);
    }
}

static float sect_clamp_with_vertical(const Point src[2], float x) {
    float y = sect_with_vertical(src, x);
    return pin_unsorted_f32(y, src[0].y, src[1].y);
}

std::span<const Point> clip(const Point src[2], const Rect& clip_rect, bool can_cull_to_the_right, Point points[MAX_POINTS]) {
    int index0, index1;
    if (src[0].y < src[1].y) { index0 = 0; index1 = 1; } else { index0 = 1; index1 = 0; }

    if (src[index1].y <= clip_rect.top()) return {};
    if (src[index0].y >= clip_rect.bottom()) return {};

    Point tmp[2] = {src[0], src[1]};

    if (src[index0].y < clip_rect.top()) {
        tmp[index0] = Point::from_xy(sect_with_horizontal(src, clip_rect.top()), clip_rect.top());
        assert(is_between_unsorted(tmp[index0].x, src[0].x, src[1].x));
    }

    if (tmp[index1].y > clip_rect.bottom()) {
        tmp[index1] = Point::from_xy(sect_with_horizontal(src, clip_rect.bottom()), clip_rect.bottom());
        assert(is_between_unsorted(tmp[index1].x, src[0].x, src[1].x));
    }

    Point result_storage[MAX_POINTS] = {Point::zero(), Point::zero(), Point::zero(), Point::zero()};
    size_t line_count = 1;
    bool reverse;

    if (src[0].x < src[1].x) {
        index0 = 0; index1 = 1; reverse = false;
    } else {
        index0 = 1; index1 = 0; reverse = true;
    }

    const Point* result = nullptr;
    size_t result_len = 0; // number of points = line_count+1

    if (tmp[index1].x <= clip_rect.left()) {
        tmp[0].x = clip_rect.left();
        tmp[1].x = clip_rect.left();
        reverse = false;
        result = tmp;
        result_len = 2;
        line_count = 1;
    } else if (tmp[index0].x >= clip_rect.right()) {
        if (can_cull_to_the_right) return {};
        tmp[0].x = clip_rect.right();
        tmp[1].x = clip_rect.right();
        reverse = false;
        result = tmp;
        result_len = 2;
        line_count = 1;
    } else {
        size_t offset = 0;
        if (tmp[index0].x < clip_rect.left()) {
            result_storage[offset] = Point::from_xy(clip_rect.left(), tmp[index0].y);
            offset += 1;
            result_storage[offset] = Point::from_xy(clip_rect.left(), sect_clamp_with_vertical(tmp, clip_rect.left()));
            assert(is_between_unsorted(result_storage[offset].y, tmp[0].y, tmp[1].y));
        } else {
            result_storage[offset] = tmp[index0];
        }
        offset += 1;

        if (tmp[index1].x > clip_rect.right()) {
            result_storage[offset] = Point::from_xy(clip_rect.right(), sect_clamp_with_vertical(tmp, clip_rect.right()));
            assert(is_between_unsorted(result_storage[offset].y, tmp[0].y, tmp[1].y));
            offset += 1;
            result_storage[offset] = Point::from_xy(clip_rect.right(), tmp[index1].y);
        } else {
            result_storage[offset] = tmp[index1];
        }

        line_count = offset;
        result = result_storage;
        result_len = line_count + 1;
    }

    if (reverse) {
        for (size_t i = 0; i <= line_count; ++i) {
            points[line_count - i] = result[i];
        }
    } else {
        for (size_t i = 0; i < result_len; ++i) points[i] = result[i];
    }

    return std::span<const Point>(points, line_count + 1);
}

static bool nested_lt(float a, float b, float dim) {
    return a <= b && (a < b || dim > 0.0f);
}

static bool contains_no_empty_check(const Rect& outer, const Rect& inner) {
    return outer.left() <= inner.left() && outer.top() <= inner.top() && outer.right() >= inner.right() && outer.bottom() >= inner.bottom();
}

bool intersect(const Point src[2], const Rect& clip_rect, Point dst[2]) {
    auto bounds_opt = Rect::from_ltrb(
        std::min(src[0].x, src[1].x),
        std::min(src[0].y, src[1].y),
        std::max(src[0].x, src[1].x),
        std::max(src[0].y, src[1].y)
    );

    if (bounds_opt) {
        Rect bounds = *bounds_opt;
        if (contains_no_empty_check(clip_rect, bounds)) {
            dst[0] = src[0]; dst[1] = src[1];
            return true;
        }
        if (nested_lt(bounds.right(), clip_rect.left(), bounds.width()) ||
            nested_lt(clip_rect.right(), bounds.left(), bounds.width()) ||
            nested_lt(bounds.bottom(), clip_rect.top(), bounds.height()) ||
            nested_lt(clip_rect.bottom(), bounds.top(), bounds.height())) {
            return false;
        }
    }

    int index0, index1;
    if (src[0].y < src[1].y) { index0 = 0; index1 = 1; } else { index0 = 1; index1 = 0; }

    Point tmp[2] = {src[0], src[1]};

    if (tmp[index0].y < clip_rect.top()) {
        tmp[index0] = Point::from_xy(sect_with_horizontal(src, clip_rect.top()), clip_rect.top());
    }

    if (tmp[index1].y > clip_rect.bottom()) {
        tmp[index1] = Point::from_xy(sect_with_horizontal(src, clip_rect.bottom()), clip_rect.bottom());
    }

    if (tmp[0].x < tmp[1].x) { index0 = 0; index1 = 1; } else { index0 = 1; index1 = 0; }

    if (tmp[index1].x <= clip_rect.left() || tmp[index0].x >= clip_rect.right()) {
        if (tmp[0].x != tmp[1].x || tmp[0].x < clip_rect.left() || tmp[0].x > clip_rect.right()) {
            return false;
        }
    }

    if (tmp[index0].x < clip_rect.left()) {
        tmp[index0] = Point::from_xy(clip_rect.left(), sect_with_vertical(src, clip_rect.left()));
    }

    if (tmp[index1].x > clip_rect.right()) {
        tmp[index1] = Point::from_xy(clip_rect.right(), sect_with_vertical(src, clip_rect.right()));
    }

    dst[0] = tmp[0]; dst[1] = tmp[1];
    return true;
}

} // namespace tiny_skia::line_clipper

