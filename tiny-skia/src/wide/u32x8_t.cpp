#include "u32x8_t.hpp"
#include "i32x8_t.hpp"
#include "f32x8_t.hpp"
#include <bit>

namespace tiny_skia::wide {

i32x8 u32x8::to_i32x8_bitcast() const { return std::bit_cast<i32x8>(*this); }
f32x8 u32x8::to_f32x8_bitcast() const { return std::bit_cast<f32x8>(*this); }
u32x8 u32x8::cmp_eq(u32x8 rhs) const { return u32x8(lo.cmp_eq(rhs.lo), hi.cmp_eq(rhs.hi)); }
u32x8 u32x8::shl(int rhs) const { return u32x8(lo.shl(rhs), hi.shl(rhs)); }
u32x8 u32x8::shr(int rhs) const { return u32x8(lo.shr(rhs), hi.shr(rhs)); }
u32x8 u32x8::operator~() const { return u32x8(~lo, ~hi); }
u32x8 u32x8::operator+(u32x8 rhs) const { return u32x8(lo + rhs.lo, hi + rhs.hi); }
u32x8 u32x8::operator&(u32x8 rhs) const { return u32x8(lo & rhs.lo, hi & rhs.hi); }
u32x8 u32x8::operator|(u32x8 rhs) const { return u32x8(lo | rhs.lo, hi | rhs.hi); }

} // namespace tiny_skia::wide

