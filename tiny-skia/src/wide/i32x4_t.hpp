// Port of tiny-skia/src/wide/i32x4_t.rs

#pragma once

#include <array>
#include <cstdint>
#include <algorithm>

namespace tiny_skia::wide {

struct f32x4;

struct i32x4 {
    std::array<int32_t, 4> v{};

    i32x4() = default;
    explicit i32x4(std::array<int32_t, 4> a) : v(a) {}

    static i32x4 splat(int32_t n) { return i32x4({n, n, n, n}); }

    i32x4 blend(i32x4 t, i32x4 f) const;
    i32x4 cmp_eq(i32x4 rhs) const;
    i32x4 cmp_gt(i32x4 rhs) const;
    i32x4 cmp_lt(i32x4 rhs) const;
    f32x4 to_f32x4() const;
    f32x4 to_f32x4_bitcast() const;

    i32x4 operator+(i32x4 rhs) const;
    i32x4 operator&(i32x4 rhs) const;
    i32x4 operator|(i32x4 rhs) const;
    i32x4 operator^(i32x4 rhs) const;
    i32x4 operator*(i32x4 rhs) const;

    bool operator==(const i32x4&) const = default;
};

} // namespace tiny_skia::wide
