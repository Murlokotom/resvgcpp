#include "i32x8_t.hpp"
#include "f32x8_t.hpp"
#include "u32x8_t.hpp"
#include <bit>

namespace tiny_skia::wide {

// Only the conversions that need `f32x8`/`u32x8` to be complete live here;
// everything else is inline in the header, as in Rust. The three x8 types are
// mutually dependent, so at least one of them has to keep these out of line.
// See i32x8_t.hpp.

f32x8 i32x8::to_f32x8() const { return f32x8(lo.to_f32x4(), hi.to_f32x4()); }
u32x8 i32x8::to_u32x8_bitcast() const { return std::bit_cast<u32x8>(*this); }
f32x8 i32x8::to_f32x8_bitcast() const { return std::bit_cast<f32x8>(*this); }

} // namespace tiny_skia::wide
