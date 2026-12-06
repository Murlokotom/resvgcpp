// Port of usvg/src/tree/geom.rs

#pragma once

#include <rect.hpp>
#include <size.hpp>
#include <transform.hpp>
#include <aspect_ratio.hpp>
#include <optional>
#include <utility>
#include <cstdint>
#include <cmath>

namespace usvg {

using Size = tiny_skia_path::Size;
using NonZeroRect = tiny_skia_path::NonZeroRect;
using Rect = tiny_skia_path::Rect;
using Transform = tiny_skia_path::Transform;

template<typename T>
inline bool approx_zero_ulps(T v, int ulps = 4);

template<>
inline bool approx_zero_ulps<float>(float v, int ulps) {
    union { float f; uint32_t u; } a{v}, b{0.0f};
    uint32_t au = (a.u & 0x80000000u) ? ~a.u : (a.u | 0x80000000u);
    uint32_t bu = (b.u & 0x80000000u) ? ~b.u : (b.u | 0x80000000u);
    uint32_t diff = au > bu ? au - bu : bu - au;
    return diff <= static_cast<uint32_t>(ulps);
}

template<>
inline bool approx_zero_ulps<double>(double v, int ulps) {
    return std::abs(v) <= ulps * 1e-15;
}

inline bool is_valid_length_f32(float v) { return v > 0.0f && std::isfinite(v); }
inline bool is_valid_length_f64(double v) { return v > 0.0 && std::isfinite(v); }

struct ViewBox {
    tiny_skia_path::NonZeroRect rect;
    svgtypes::AspectRatio aspect;

    tiny_skia_path::Transform to_transform(const tiny_skia_path::Size& img_size) const;
};

struct BBox {
    float left = 3.402823466e+38F;
    float top = 3.402823466e+38F;
    float right = -3.402823466e+38F;
    float bottom = -3.402823466e+38F;

    BBox() = default;
    explicit BBox(const tiny_skia_path::Rect& r);
    explicit BBox(const tiny_skia_path::NonZeroRect& r);

    bool is_default() const;
    BBox expand(const tiny_skia_path::Rect& r) const;
    BBox expand(const tiny_skia_path::NonZeroRect& r) const;
    BBox expand(const BBox& r) const;
    std::optional<tiny_skia_path::Rect> to_rect() const;
    std::optional<tiny_skia_path::NonZeroRect> to_non_zero_rect() const;
};

std::pair<float,float> aligned_pos(svgtypes::Align align, float x, float y, float w, float h);

} // namespace usvg
