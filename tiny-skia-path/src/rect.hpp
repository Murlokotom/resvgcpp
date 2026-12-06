// Port of tiny-skia-path/src/rect.rs

#pragma once

#include <cstdint>
#include <optional>
#include <algorithm>
#include <cmath>
#include "floating_point.hpp"
#include "lib.hpp"
#include "size.hpp"
#include "f32x4_t.hpp"

namespace tiny_skia_path {

struct Transform;
struct NonZeroRect;

struct IntRect {
    int32_t x_val;
    int32_t y_val;
    LengthU32 width_len;
    LengthU32 height_len;

    static std::optional<IntRect> from_xywh(int32_t x, int32_t y, uint32_t w, uint32_t h);
    static std::optional<IntRect> from_ltrb(int32_t left, int32_t top, int32_t right, int32_t bottom);

    int32_t x() const { return x_val; }
    int32_t y() const { return y_val; }
    uint32_t width() const { return width_len.get(); }
    uint32_t height() const { return height_len.get(); }
    int32_t left() const { return x_val; }
    int32_t top() const { return y_val; }
    int32_t right() const { return x_val + static_cast<int32_t>(width_len.get()); }
    int32_t bottom() const { return y_val + static_cast<int32_t>(height_len.get()); }
    IntSize size() const { return IntSize::from_wh_safe(width_len, height_len); }

    bool contains(const IntRect& other) const;
    std::optional<IntRect> intersect(const IntRect& other) const;
    std::optional<IntRect> inset(int32_t dx, int32_t dy) const;
    std::optional<IntRect> make_outset(int32_t dx, int32_t dy) const;
    std::optional<IntRect> translate(int32_t tx, int32_t ty) const;
    std::optional<IntRect> translate_to(int32_t x, int32_t y) const;
    struct Rect to_rect() const;

    bool operator==(const IntRect&) const = default;
};

struct Rect {
    FiniteF32 left_f;
    FiniteF32 top_f;
    FiniteF32 right_f;
    FiniteF32 bottom_f;

    static std::optional<Rect> from_ltrb(float left, float top, float right, float bottom);
    static std::optional<Rect> from_xywh(float x, float y, float w, float h);

    float left() const { return left_f.get(); }
    float top() const { return top_f.get(); }
    float right() const { return right_f.get(); }
    float bottom() const { return bottom_f.get(); }
    float x() const { return left_f.get(); }
    float y() const { return top_f.get(); }
    float width() const { return right_f.get() - left_f.get(); }
    float height() const { return bottom_f.get() - top_f.get(); }
    bool is_empty() const { return left_f == right_f || top_f == bottom_f; }

    std::optional<IntRect> round() const;
    std::optional<IntRect> round_out() const;
    std::optional<Rect> intersect(const Rect& other) const;
    std::optional<Rect> join(const Rect& other) const;
    static std::optional<Rect> from_points(const Point* points, size_t count);
    std::optional<Rect> inset(float dx, float dy) const;
    std::optional<Rect> outset(float dx, float dy) const { return inset(-dx, -dy); }
    std::optional<Rect> transform(const Transform& ts) const;
    Rect bbox_transform(const NonZeroRect& bbox) const;
    std::optional<NonZeroRect> to_non_zero_rect() const;

    bool operator==(const Rect&) const = default;
};

struct NonZeroRect {
    FiniteF32 left_f;
    FiniteF32 top_f;
    FiniteF32 right_f;
    FiniteF32 bottom_f;

    static std::optional<NonZeroRect> from_ltrb(float left, float top, float right, float bottom);
    static std::optional<NonZeroRect> from_xywh(float x, float y, float w, float h);

    float left() const { return left_f.get(); }
    float top() const { return top_f.get(); }
    float right() const { return right_f.get(); }
    float bottom() const { return bottom_f.get(); }
    float x() const { return left_f.get(); }
    float y() const { return top_f.get(); }
    float width() const { return right_f.get() - left_f.get(); }
    float height() const { return bottom_f.get() - top_f.get(); }

    Size size() const;
    std::optional<NonZeroRect> translate_to(float x, float y) const;
    std::optional<NonZeroRect> transform(const Transform& ts) const;
    NonZeroRect bbox_transform(const NonZeroRect& bbox) const;
    Rect to_rect() const;
    IntRect to_int_rect() const;

    bool operator==(const NonZeroRect&) const = default;
};

} // namespace tiny_skia_path
