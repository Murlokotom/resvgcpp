// Port of tiny-skia/src/wide/u32x8_t.rs

#pragma once
#include <array>
#include <cstdint>
#include "u32x4_t.hpp"

namespace tiny_skia::wide {
struct f32x8;
struct i32x8;

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp. The two bit-casts stay in
// u32x8_t.cpp for the same include-cycle reason as in i32x8_t.hpp.
struct u32x8 {
    u32x4 lo, hi;
    u32x8() = default;
    u32x8(u32x4 l, u32x4 h) : lo(l), hi(h) {}
    static u32x8 splat(uint32_t n) { return u32x8(u32x4::splat(n), u32x4::splat(n)); }

    i32x8 to_i32x8_bitcast() const;
    f32x8 to_f32x8_bitcast() const;

    u32x8 cmp_eq(u32x8 rhs) const { return u32x8(lo.cmp_eq(rhs.lo), hi.cmp_eq(rhs.hi)); }
    u32x8 shl(int rhs) const { return u32x8(lo.shl(rhs), hi.shl(rhs)); }
    u32x8 shr(int rhs) const { return u32x8(lo.shr(rhs), hi.shr(rhs)); }
    u32x8 operator~() const { return u32x8(~lo, ~hi); }
    u32x8 operator+(u32x8 rhs) const { return u32x8(lo + rhs.lo, hi + rhs.hi); }
    u32x8 operator&(u32x8 rhs) const { return u32x8(lo & rhs.lo, hi & rhs.hi); }
    u32x8 operator|(u32x8 rhs) const { return u32x8(lo | rhs.lo, hi | rhs.hi); }

    bool operator==(const u32x8&) const = default;
};
} // namespace tiny_skia::wide
