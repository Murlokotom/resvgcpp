#include "i32x8_t.hpp"
#include "f32x8_t.hpp"
#include "u32x8_t.hpp"
#include <bit>

namespace tiny_skia::wide {

i32x8 i32x8::blend(i32x8 t, i32x8 f) const { return i32x8(lo.blend(t.lo, f.lo), hi.blend(t.hi, f.hi)); }
i32x8 i32x8::cmp_eq(i32x8 rhs) const { return i32x8(lo.cmp_eq(rhs.lo), hi.cmp_eq(rhs.hi)); }
i32x8 i32x8::cmp_gt(i32x8 rhs) const { return i32x8(lo.cmp_gt(rhs.lo), hi.cmp_gt(rhs.hi)); }
i32x8 i32x8::cmp_lt(i32x8 rhs) const { return i32x8(lo.cmp_lt(rhs.lo), hi.cmp_lt(rhs.hi)); }
f32x8 i32x8::to_f32x8() const { return f32x8(lo.to_f32x4(), hi.to_f32x4()); }
u32x8 i32x8::to_u32x8_bitcast() const { return std::bit_cast<u32x8>(*this); }
f32x8 i32x8::to_f32x8_bitcast() const { return std::bit_cast<f32x8>(*this); }
i32x8 i32x8::operator+(i32x8 rhs) const { return i32x8(lo + rhs.lo, hi + rhs.hi); }
i32x8 i32x8::operator&(i32x8 rhs) const { return i32x8(lo & rhs.lo, hi & rhs.hi); }
i32x8 i32x8::operator*(i32x8 rhs) const { return i32x8(lo * rhs.lo, hi * rhs.hi); }
i32x8 i32x8::operator|(i32x8 rhs) const { return i32x8(lo | rhs.lo, hi | rhs.hi); }
i32x8 i32x8::operator^(i32x8 rhs) const { return i32x8(lo ^ rhs.lo, hi ^ rhs.hi); }

} // namespace tiny_skia::wide

