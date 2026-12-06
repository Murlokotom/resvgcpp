// Port of tiny-skia/src/wide/i32x8_t.rs

#pragma once
#include <array>
#include <cstdint>
#include "i32x4_t.hpp"

namespace tiny_skia::wide {
struct f32x8;
struct u32x8;
struct i32x8 {
    i32x4 lo, hi;
    i32x8() = default;
    i32x8(i32x4 l, i32x4 h) : lo(l), hi(h) {}
    static i32x8 splat(int32_t n) { return i32x8(i32x4::splat(n), i32x4::splat(n)); }
    i32x8 blend(i32x8 t, i32x8 f) const;
    i32x8 cmp_eq(i32x8 rhs) const;
    i32x8 cmp_gt(i32x8 rhs) const;
    i32x8 cmp_lt(i32x8 rhs) const;
    f32x8 to_f32x8() const;
    u32x8 to_u32x8_bitcast() const;
    f32x8 to_f32x8_bitcast() const;
    i32x8 operator+(i32x8 rhs) const;
    i32x8 operator&(i32x8 rhs) const;
    i32x8 operator*(i32x8 rhs) const;
    i32x8 operator|(i32x8 rhs) const;
    i32x8 operator^(i32x8 rhs) const;
    bool operator==(const i32x8&) const = default;
};
} // namespace tiny_skia::wide
