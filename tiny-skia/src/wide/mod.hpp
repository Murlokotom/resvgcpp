// Port of tiny-skia/src/wide/mod.rs

#pragma once

#include <cstdint>
#include <algorithm>
#include <cmath>

namespace tiny_skia::wide {

template <typename T>
inline T generic_bit_blend(T mask, T y, T n) {
    return n ^ ((n ^ y) & mask);
}

struct FasterMinMax {
    static inline float min(float a, float b) { return b < a ? b : a; }
    static inline float max(float a, float b) { return a < b ? b : a; }
};

} // namespace tiny_skia::wide

#include "i32x4_t.hpp"
#include "u32x4_t.hpp"
#include "f32x4_t.hpp"
#include "i32x8_t.hpp"
#include "u32x8_t.hpp"
#include "f32x8_t.hpp"
#include "u16x16_t.hpp"
#include "f32x16_t.hpp"
