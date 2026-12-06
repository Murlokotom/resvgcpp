// Port of tiny-skia/src/wide/f32x8_t.rs

#pragma once
#include <array>
#include <cstdint>
#include "f32x4_t.hpp"
#include "i32x8_t.hpp"
#include "u32x8_t.hpp"

namespace tiny_skia::wide {

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp. Only the bit-cast conversions stay
// in f32x8_t.cpp: `i32x8`/`u32x8` declare them and include this header's
// dependencies, so they cannot be inline here without an include cycle.
struct f32x8 {
    f32x4 lo, hi;
    f32x8() = default;
    f32x8(f32x4 l, f32x4 h) : lo(l), hi(h) {}
    static f32x8 splat(float n) { return f32x8(f32x4::splat(n), f32x4::splat(n)); }

    f32x8 floor() const {
        auto roundtrip = trunc_int().to_f32x8();
        return roundtrip - roundtrip.cmp_gt(*this).blend(f32x8::splat(1.0f), f32x8::splat(0.0f));
    }
    f32x8 fract() const { return *this - floor(); }
    f32x8 normalize() const { return max(f32x8::splat(0.0f)).min(f32x8::splat(1.0f)); }

    i32x8 to_i32x8_bitcast() const;
    u32x8 to_u32x8_bitcast() const;

    f32x8 cmp_eq(f32x8 rhs) const { return f32x8(lo.cmp_eq(rhs.lo), hi.cmp_eq(rhs.hi)); }
    f32x8 cmp_ne(f32x8 rhs) const { return f32x8(lo.cmp_ne(rhs.lo), hi.cmp_ne(rhs.hi)); }
    f32x8 cmp_ge(f32x8 rhs) const { return f32x8(lo.cmp_ge(rhs.lo), hi.cmp_ge(rhs.hi)); }
    f32x8 cmp_gt(f32x8 rhs) const { return f32x8(lo.cmp_gt(rhs.lo), hi.cmp_gt(rhs.hi)); }
    f32x8 cmp_le(f32x8 rhs) const { return f32x8(lo.cmp_le(rhs.lo), hi.cmp_le(rhs.hi)); }
    f32x8 cmp_lt(f32x8 rhs) const { return f32x8(lo.cmp_lt(rhs.lo), hi.cmp_lt(rhs.hi)); }

    f32x8 blend(f32x8 t, f32x8 f) const { return f32x8(lo.blend(t.lo, f.lo), hi.blend(t.hi, f.hi)); }

    f32x8 abs() const {
        auto non_sign_bits = f32x8::splat(std::bit_cast<float>(uint32_t(0x7FFFFFFFu)));
        return (*this) & non_sign_bits;
    }
    f32x8 max(f32x8 rhs) const { return f32x8(lo.max(rhs.lo), hi.max(rhs.hi)); }
    f32x8 min(f32x8 rhs) const { return f32x8(lo.min(rhs.lo), hi.min(rhs.hi)); }

    f32x8 is_finite() const;

    f32x8 round() const { return f32x8(lo.round(), hi.round()); }
    i32x8 round_int() const;
    i32x8 trunc_int() const;
    f32x8 recip_fast() const { return f32x8(lo.recip_fast(), hi.recip_fast()); }
    f32x8 recip_sqrt() const { return f32x8(lo.recip_sqrt(), hi.recip_sqrt()); }
    f32x8 sqrt() const { return f32x8(lo.sqrt(), hi.sqrt()); }

    f32x8 powf(float exp) const;

    f32x8 operator+(f32x8 rhs) const { return f32x8(lo + rhs.lo, hi + rhs.hi); }
    f32x8& operator+=(f32x8 rhs) { *this = *this + rhs; return *this; }
    f32x8 operator-(f32x8 rhs) const { return f32x8(lo - rhs.lo, hi - rhs.hi); }
    f32x8 operator*(f32x8 rhs) const { return f32x8(lo * rhs.lo, hi * rhs.hi); }
    f32x8& operator*=(f32x8 rhs) { *this = *this * rhs; return *this; }
    f32x8 operator/(f32x8 rhs) const { return f32x8(lo / rhs.lo, hi / rhs.hi); }
    f32x8 operator&(f32x8 rhs) const { return f32x8(lo & rhs.lo, hi & rhs.hi); }
    f32x8 operator|(f32x8 rhs) const { return f32x8(lo | rhs.lo, hi | rhs.hi); }
    f32x8 operator^(f32x8 rhs) const { return f32x8(lo ^ rhs.lo, hi ^ rhs.hi); }
    f32x8 operator-() const { return f32x8::splat(0.0f) - *this; }
    f32x8 operator~() const { return f32x8(~lo, ~hi); }
    bool operator==(const f32x8& rhs) const { return lo == rhs.lo && hi == rhs.hi; }
};
} // namespace tiny_skia::wide
