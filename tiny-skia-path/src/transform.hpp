// Port of tiny-skia-path/src/transform.rs

#pragma once

#include <optional>
#include <cmath>
#include <cassert>
#include "lib.hpp"
#include "scalar.hpp"

namespace tiny_skia_path {

struct NonZeroRect;

struct Transform {
    float sx = 1.0f;
    float kx = 0.0f;
    float ky = 0.0f;
    float sy = 1.0f;
    float tx = 0.0f;
    float ty = 0.0f;

    static Transform identity() { return Transform{}; }

    static Transform from_row(float sx, float ky, float kx, float sy, float tx, float ty) {
        return Transform{sx, kx, ky, sy, tx, ty};
    }

    static Transform from_translate(float tx, float ty) { return from_row(1.0f,0.0f,0.0f,1.0f,tx,ty); }

    static Transform from_scale(float sx, float sy) { return from_row(sx,0.0f,0.0f,sy,0.0f,0.0f); }

    static Transform from_skew(float kx, float ky) { return from_row(1.0f,ky,kx,1.0f,0.0f,0.0f); }

    static Transform from_rotate(float angle) {
        float v = angle * 3.14159265358979323846f / 180.0f;
        float a = std::cos(v);
        float b = std::sin(v);
        float c = -b;
        float d = a;
        return from_row(a,b,c,d,0.0f,0.0f);
    }

    static Transform from_rotate_at(float angle, float tx, float ty) {
        Transform ts = identity();
        ts = ts.pre_translate(tx, ty);
        ts = ts.pre_concat(from_rotate(angle));
        ts = ts.pre_translate(-tx, -ty);
        return ts;
    }

    static Transform from_bbox(const NonZeroRect& bbox);

    bool is_finite() const {
        return std::isfinite(sx) && std::isfinite(ky) && std::isfinite(kx) && std::isfinite(sy) && std::isfinite(tx) && std::isfinite(ty);
    }

    bool is_valid() const {
        if (is_finite()) {
            auto [sx_, sy_] = get_scale();
            return !(scalar::is_nearly_zero_within_tolerance(sx_, std::numeric_limits<float>::epsilon()) ||
                     scalar::is_nearly_zero_within_tolerance(sy_, std::numeric_limits<float>::epsilon()));
        }
        return false;
    }

    bool is_identity() const { return *this == Transform{}; }
    bool is_scale() const { return has_scale() && !has_skew() && !has_translate(); }
    bool is_skew() const { return !has_scale() && has_skew() && !has_translate(); }
    bool is_translate() const { return !has_scale() && !has_skew() && has_translate(); }
    bool is_scale_translate() const { return (has_scale() || has_translate()) && !has_skew(); }
    bool has_scale() const { return sx != 1.0f || sy != 1.0f; }
    bool has_skew() const { return kx != 0.0f || ky != 0.0f; }
    bool has_translate() const { return tx != 0.0f || ty != 0.0f; }

    std::pair<float,float> get_scale() const {
        float x_scale = std::sqrt(sx*sx + kx*kx);
        float y_scale = std::sqrt(ky*ky + sy*sy);
        return {x_scale, y_scale};
    }

    Transform pre_scale(float sx_, float sy_) const { return pre_concat(from_scale(sx_, sy_)); }
    Transform post_scale(float sx_, float sy_) const { return post_concat(from_scale(sx_, sy_)); }
    Transform pre_translate(float tx_, float ty_) const { return pre_concat(from_translate(tx_, ty_)); }
    Transform post_translate(float tx_, float ty_) const { return post_concat(from_translate(tx_, ty_)); }
    Transform pre_rotate(float angle) const { return pre_concat(from_rotate(angle)); }
    Transform post_rotate(float angle) const { return post_concat(from_rotate(angle)); }
    Transform pre_rotate_at(float angle, float tx_, float ty_) const { return pre_concat(from_rotate_at(angle, tx_, ty_)); }
    Transform post_rotate_at(float angle, float tx_, float ty_) const { return post_concat(from_rotate_at(angle, tx_, ty_)); }

    Transform pre_concat(const Transform& other) const;
    Transform post_concat(const Transform& other) const;

    static Transform from_sin_cos(float sin, float cos) { return from_row(cos,sin,-sin,cos,0.0f,0.0f); }

    void map_point(Point& point) const;
    void map_points(Point* points, size_t count) const;

    std::optional<Transform> invert() const;

    bool operator==(const Transform&) const = default;
};

Transform concat(const Transform& a, const Transform& b);

} // namespace tiny_skia_path
