// Port of tiny-skia/src/wide/f32x16_t.rs

#pragma once
#include "f32x8_t.hpp"

namespace tiny_skia::wide {
struct u16x16;
struct f32x16 {
    f32x8 lo, hi;
    f32x16() = default;
    f32x16(f32x8 l, f32x8 h) : lo(l), hi(h) {}
    static f32x16 splat(float n) { return f32x16(f32x8::splat(n), f32x8::splat(n)); }
    f32x16 abs() const;
    f32x16 cmp_gt(const f32x16& rhs) const;
    f32x16 blend(f32x16 t, f32x16 f) const;
    f32x16 normalize() const;
    f32x16 floor() const;
    f32x16 sqrt() const;
    f32x16 round() const;
    void save_to_u16x16(u16x16* dst) const;
    f32x16 operator+(f32x16 rhs) const;
    f32x16 operator-(f32x16 rhs) const;
    f32x16 operator*(f32x16 rhs) const;
};
} // namespace tiny_skia::wide
