#include "u32x8_t.hpp"
#include "i32x8_t.hpp"
#include "f32x8_t.hpp"
#include <bit>

namespace tiny_skia::wide {

// Only the bit-casts that need the other x8 types to be complete live here;
// everything else is inline in the header, as in Rust. See u32x8_t.hpp.

i32x8 u32x8::to_i32x8_bitcast() const { return std::bit_cast<i32x8>(*this); }
f32x8 u32x8::to_f32x8_bitcast() const { return std::bit_cast<f32x8>(*this); }

} // namespace tiny_skia::wide
