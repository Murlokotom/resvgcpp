// Port of tiny-skia/src/fixed_point.rs

#pragma once

#include <cstdint>
#include <cassert>
#include <algorithm>
#include <limits>

#include "math.hpp"
#include "floating_point.hpp"

namespace tiny_skia {

using FDot6 = int32_t;
using FDot8 = int32_t;
using FDot16 = int32_t;

namespace fdot6 {

inline constexpr FDot6 ONE = 64;

inline FDot6 from_i32(int32_t n) {
    assert(static_cast<int32_t>(static_cast<int16_t>(n)) == n);
    return n << 6;
}

inline FDot6 from_f32(float n) {
    return static_cast<int32_t>(n * 64.0f);
}

inline FDot6 floor(FDot6 n) {
    return n >> 6;
}

inline FDot6 ceil(FDot6 n) {
    return (n + 63) >> 6;
}

inline FDot6 round(FDot6 n) {
    return (n + 32) >> 6;
}

inline FDot16 to_fdot16(FDot6 n) {
    assert((left_shift(n, 10) >> 10) == n);
    return left_shift(n, 10);
}

inline bool can_convert_to_fdot16(FDot6 n) {
    int32_t max_dot6 = std::numeric_limits<int32_t>::max() >> (16 - 6);
    return std::abs(n) <= max_dot6;
}

inline uint8_t small_scale(uint8_t value, FDot6 dot6) {
    assert(static_cast<uint32_t>(dot6) <= 64u);
    return static_cast<uint8_t>((static_cast<int32_t>(value) * dot6) >> 6);
}

FDot16 div(FDot6 a, FDot6 b);

} // namespace fdot6

namespace fdot8 {

inline FDot8 from_fdot16(FDot16 x) {
    return (x + 0x80) >> 8;
}

} // namespace fdot8

namespace fdot16 {

inline constexpr FDot16 HALF = (1 << 16) / 2;
inline constexpr FDot16 ONE = 1 << 16;

inline FDot16 from_f32(float x) {
    return tiny_skia_path::SaturateCast<float>::saturate_from(x * static_cast<float>(ONE));
}

inline int32_t floor_to_i32(FDot16 x) {
    return x >> 16;
}

inline int32_t ceil_to_i32(FDot16 x) {
    return (x + ONE - 1) >> 16;
}

inline int32_t round_to_i32(FDot16 x) {
    return (x + HALF) >> 16;
}

inline FDot16 mul(FDot16 a, FDot16 b) {
    return static_cast<FDot16>((static_cast<int64_t>(a) * static_cast<int64_t>(b)) >> 16);
}

inline FDot16 div(FDot6 numer, FDot6 denom) {
    int64_t v = left_shift64(static_cast<int64_t>(numer), 16) / static_cast<int64_t>(denom);
    int64_t n = bound<int64_t>(static_cast<int64_t>(std::numeric_limits<int32_t>::min()), v, static_cast<int64_t>(std::numeric_limits<int32_t>::max()));
    return static_cast<int32_t>(n);
}

inline FDot16 fast_div(FDot6 a, FDot6 b) {
    assert((left_shift(a, 16) >> 16) == a);
    assert(b != 0);
    return left_shift(a, 16) / b;
}

} // namespace fdot16

} // namespace tiny_skia
