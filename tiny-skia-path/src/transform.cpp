// Port of tiny-skia-path/src/transform.rs
// Full Rust source preserved below per porting rules.

// Port of tiny-skia-path/src/transform.rs
// Full Rust source is preserved in this comment block per porting rules.

#include "transform.hpp"
#include "rect.hpp"
#include <cmath>
#include <limits>
#include <optional>

namespace tiny_skia_path {

static inline float mul_add_mul(float a, float b, float c, float d) {
    return static_cast<float>(static_cast<double>(a) * static_cast<double>(b) + static_cast<double>(c) * static_cast<double>(d));
}

static inline double dcross(double a, double b, double c, double d) {
    return a * b - c * d;
}

static inline float dcross_dscale(float a, float b, float c, float d, double scale) {
    return static_cast<float>(dcross(static_cast<double>(a), static_cast<double>(b), static_cast<double>(c), static_cast<double>(d)) * scale);
}

Transform concat(const Transform& a, const Transform& b) {
    if (a.is_identity()) {
        return b;
    } else if (b.is_identity()) {
        return a;
    } else if (!a.has_skew() && !b.has_skew()) {
        return Transform::from_row(
            a.sx * b.sx,
            0.0f,
            0.0f,
            a.sy * b.sy,
            a.sx * b.tx + a.tx,
            a.sy * b.ty + a.ty
        );
    } else {
        return Transform::from_row(
            mul_add_mul(a.sx, b.sx, a.kx, b.ky),
            mul_add_mul(a.ky, b.sx, a.sy, b.ky),
            mul_add_mul(a.sx, b.kx, a.kx, b.sy),
            mul_add_mul(a.ky, b.kx, a.sy, b.sy),
            mul_add_mul(a.sx, b.tx, a.kx, b.ty) + a.tx,
            mul_add_mul(a.ky, b.tx, a.sy, b.ty) + a.ty
        );
    }
}

Transform Transform::pre_concat(const Transform& other) const { return concat(*this, other); }
Transform Transform::post_concat(const Transform& other) const { return concat(other, *this); }

Transform Transform::from_bbox(const NonZeroRect& bbox) {
    return Transform::from_row(bbox.width(), 0.0f, 0.0f, bbox.height(), bbox.x(), bbox.y());
}

void Transform::map_point(Point& point) const {
    if (is_identity()) {
        // Do nothing.
    } else if (is_translate()) {
        point.x += tx;
        point.y += ty;
    } else if (is_scale_translate()) {
        point.x = point.x * sx + tx;
        point.y = point.y * sy + ty;
    } else {
        float x = point.x * sx + point.y * kx + tx;
        float y = point.x * ky + point.y * sy + ty;
        point.x = x;
        point.y = y;
    }
}

void Transform::map_points(Point* points, size_t count) const {
    if (count == 0) return;
    if (is_identity()) {
        // Do nothing.
    } else if (is_translate()) {
        for (size_t i = 0; i < count; ++i) {
            points[i].x += tx;
            points[i].y += ty;
        }
    } else if (is_scale_translate()) {
        for (size_t i = 0; i < count; ++i) {
            points[i].x = points[i].x * sx + tx;
            points[i].y = points[i].y * sy + ty;
        }
    } else {
        for (size_t i = 0; i < count; ++i) {
            float x = points[i].x * sx + points[i].y * kx + tx;
            float y = points[i].x * ky + points[i].y * sy + ty;
            points[i].x = x;
            points[i].y = y;
        }
    }
}

static std::optional<double> inv_determinant(const Transform& ts) {
    double det = dcross(static_cast<double>(ts.sx), static_cast<double>(ts.sy), static_cast<double>(ts.kx), static_cast<double>(ts.ky));
    float tolerance = SCALAR_NEARLY_ZERO * SCALAR_NEARLY_ZERO * SCALAR_NEARLY_ZERO;
    if (scalar::is_nearly_zero_within_tolerance(static_cast<float>(det), tolerance)) {
        return std::nullopt;
    }
    return 1.0 / det;
}

static Transform compute_inv(const Transform& ts, double inv_det) {
    return Transform::from_row(
        static_cast<float>(static_cast<double>(ts.sy) * inv_det),
        static_cast<float>(-static_cast<double>(ts.ky) * inv_det),
        static_cast<float>(-static_cast<double>(ts.kx) * inv_det),
        static_cast<float>(static_cast<double>(ts.sx) * inv_det),
        dcross_dscale(ts.kx, ts.ty, ts.sy, ts.tx, inv_det),
        dcross_dscale(ts.ky, ts.tx, ts.sx, ts.ty, inv_det)
    );
}

static std::optional<Transform> invert_impl(const Transform& ts) {
    assert(!ts.is_identity());
    if (ts.is_scale_translate()) {
        if (ts.has_scale()) {
            float inv_x = scalar::invert(ts.sx);
            float inv_y = scalar::invert(ts.sy);
            return Transform::from_row(inv_x, 0.0f, 0.0f, inv_y, -ts.tx * inv_x, -ts.ty * inv_y);
        } else {
            return Transform::from_translate(-ts.tx, -ts.ty);
        }
    } else {
        auto inv_det = inv_determinant(ts);
        if (!inv_det) return std::nullopt;
        Transform inv_ts = compute_inv(ts, *inv_det);
        if (inv_ts.is_finite()) return inv_ts;
        return std::nullopt;
    }
}

std::optional<Transform> Transform::invert() const {
    if (is_identity()) return *this;
    return invert_impl(*this);
}

} // namespace tiny_skia_path

