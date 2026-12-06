// Port of tiny-skia/src/wide/mod.rs

#pragma once

#include <cstdint>
#include <algorithm>
#include <cmath>

namespace tiny_skia::wide {

// `generic_bit_blend` and `FasterMinMax` are defined in f32x4_t.hpp in this
// port. In Rust they live in `mod.rs` and the submodules reach them through
// `super::`, which C++ cannot do without an include cycle: `mod.hpp` includes
// every type header, so a type header cannot include `mod.hpp`. Keeping the one
// definition in f32x4_t.hpp (which `mod.hpp` includes first) gives every user
// of `wide/mod.hpp` the same names.

} // namespace tiny_skia::wide

#include "i32x4_t.hpp"
#include "u32x4_t.hpp"
#include "f32x4_t.hpp"
#include "i32x8_t.hpp"
#include "u32x8_t.hpp"
#include "f32x8_t.hpp"
#include "u16x16_t.hpp"
#include "f32x16_t.hpp"
