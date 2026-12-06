// Port of tiny-skia/src/wide/i32x8_t.rs

#pragma once
#include <array>
#include <cstdint>
#include "i32x4_t.hpp"

namespace tiny_skia::wide {
struct f32x8;
struct u32x8;

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp. The four conversions that need
// `f32x8`/`u32x8` to be complete stay in i32x8_t.cpp, because the three x8
// types are mutually dependent and cannot all be included from one another.
struct i32x8 {
    i32x4 lo, hi;
    i32x8() = default;
    i32x8(i32x4 l, i32x4 h) : lo(l), hi(h) {}
    static i32x8 splat(int32_t n) { return i32x8(i32x4::splat(n), i32x4::splat(n)); }

    i32x8 blend(i32x8 t, i32x8 f) const { return i32x8(lo.blend(t.lo, f.lo), hi.blend(t.hi, f.hi)); }
    i32x8 cmp_eq(i32x8 rhs) const { return i32x8(lo.cmp_eq(rhs.lo), hi.cmp_eq(rhs.hi)); }
    i32x8 cmp_gt(i32x8 rhs) const { return i32x8(lo.cmp_gt(rhs.lo), hi.cmp_gt(rhs.hi)); }
    i32x8 cmp_lt(i32x8 rhs) const { return i32x8(lo.cmp_lt(rhs.lo), hi.cmp_lt(rhs.hi)); }

    f32x8 to_f32x8() const;
    u32x8 to_u32x8_bitcast() const;
    f32x8 to_f32x8_bitcast() const;

    i32x8 operator+(i32x8 rhs) const { return i32x8(lo + rhs.lo, hi + rhs.hi); }
    i32x8 operator&(i32x8 rhs) const { return i32x8(lo & rhs.lo, hi & rhs.hi); }
    i32x8 operator*(i32x8 rhs) const { return i32x8(lo * rhs.lo, hi * rhs.hi); }
    i32x8 operator|(i32x8 rhs) const { return i32x8(lo | rhs.lo, hi | rhs.hi); }
    i32x8 operator^(i32x8 rhs) const { return i32x8(lo ^ rhs.lo, hi ^ rhs.hi); }

    bool operator==(const i32x8&) const = default;
};
} // namespace tiny_skia::wide
