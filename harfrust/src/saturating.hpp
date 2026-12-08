// Port of the saturating `i32` helpers the Rust sources use directly.
//
// Rust's `saturating_add`/`saturating_sub`/`saturating_neg` are defined
// behaviour on overflow; C++ signed overflow is undefined, so a port that wrote
// `a + b` would be subtly wrong at the extremes and could be optimised into
// something else entirely. These are the exact Rust semantics.

#pragma once

#include <cstdint>

namespace harfrust {

/// Port of Rust's `i32::saturating_add`.
[[nodiscard]] constexpr int32_t saturating_add_i32(int32_t a, int32_t b) {
    const int64_t sum = int64_t(a) + int64_t(b);
    if (sum > INT32_MAX) return INT32_MAX;
    if (sum < INT32_MIN) return INT32_MIN;
    return int32_t(sum);
}

/// Port of Rust's `i32::saturating_sub`.
[[nodiscard]] constexpr int32_t saturating_sub_i32(int32_t a, int32_t b) {
    const int64_t diff = int64_t(a) - int64_t(b);
    if (diff > INT32_MAX) return INT32_MAX;
    if (diff < INT32_MIN) return INT32_MIN;
    return int32_t(diff);
}

/// Port of Rust's `i32::saturating_neg`.
[[nodiscard]] constexpr int32_t saturating_neg_i32(int32_t a) {
    if (a == INT32_MIN) return INT32_MAX;
    return -a;
}

/// Port of `clamp_i64_to_i32`.
[[nodiscard]] constexpr int32_t clamp_i64_to_i32(int64_t value) {
    if (value > INT32_MAX) return INT32_MAX;
    if (value < INT32_MIN) return INT32_MIN;
    return int32_t(value);
}

} // namespace harfrust
