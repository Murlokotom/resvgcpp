// Port of tiny-skia/src/wide/f32x8_t.rs

#pragma once
#include <array>
#include <cstdint>
#include "f32x4_t.hpp"

namespace tiny_skia::wide {
struct i32x8;
struct u32x8;
struct f32x8 {
    f32x4 lo, hi;
    f32x8() = default;
    f32x8(f32x4 l, f32x4 h) : lo(l), hi(h) {}
    static f32x8 splat(float n) { return f32x8(f32x4::splat(n), f32x4::splat(n)); }
    f32x8 floor() const;
    f32x8 fract() const;
    f32x8 normalize() const;
    i32x8 to_i32x8_bitcast() const;
    u32x8 to_u32x8_bitcast() const;
    f32x8 cmp_eq(f32x8 rhs) const;
    f32x8 cmp_ne(f32x8 rhs) const;
    f32x8 cmp_ge(f32x8 rhs) const;
    f32x8 cmp_gt(f32x8 rhs) const;
    f32x8 cmp_le(f32x8 rhs) const;
    f32x8 cmp_lt(f32x8 rhs) const;
    f32x8 blend(f32x8 t, f32x8 f) const;
    f32x8 abs() const;
    f32x8 max(f32x8 rhs) const;
    f32x8 min(f32x8 rhs) const;
    f32x8 is_finite() const;
    f32x8 round() const;
    i32x8 round_int() const;
    i32x8 trunc_int() const;
    f32x8 recip_fast() const;
    f32x8 recip_sqrt() const;
    f32x8 sqrt() const;
    f32x8 powf(float exp) const;
    f32x8 operator+(f32x8 rhs) const;
    f32x8& operator+=(f32x8 rhs);
    f32x8 operator-(f32x8 rhs) const;
    f32x8 operator*(f32x8 rhs) const;
    f32x8& operator*=(f32x8 rhs);
    f32x8 operator/(f32x8 rhs) const;
    f32x8 operator&(f32x8 rhs) const;
    f32x8 operator|(f32x8 rhs) const;
    f32x8 operator^(f32x8 rhs) const;
    f32x8 operator-() const;
    f32x8 operator~() const;
    bool operator==(const f32x8& rhs) const;
};
} // namespace tiny_skia::wide
