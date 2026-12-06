// Port of tiny-skia/src/wide/f32x4_t.rs

#pragma once

#include <array>
#include <cstdint>

namespace tiny_skia::wide {

struct i32x4;

struct f32x4 {
    std::array<float, 4> v{};

    f32x4() = default;
    explicit f32x4(std::array<float, 4> a) : v(a) {}

    static f32x4 splat(float n) { return f32x4({n, n, n, n}); }

    f32x4 floor() const;
    f32x4 abs() const;
    f32x4 max(f32x4 rhs) const;
    f32x4 min(f32x4 rhs) const;
    f32x4 cmp_eq(f32x4 rhs) const;
    f32x4 cmp_ne(f32x4 rhs) const;
    f32x4 cmp_ge(f32x4 rhs) const;
    f32x4 cmp_gt(f32x4 rhs) const;
    f32x4 cmp_le(f32x4 rhs) const;
    f32x4 cmp_lt(f32x4 rhs) const;
    f32x4 blend(f32x4 t, f32x4 f) const;
    f32x4 round() const;
    i32x4 round_int() const;
    i32x4 trunc_int() const;
    f32x4 recip_fast() const;
    f32x4 recip_sqrt() const;
    f32x4 sqrt() const;

    f32x4 operator+(f32x4 rhs) const;
    f32x4& operator+=(f32x4 rhs);
    f32x4 operator-(f32x4 rhs) const;
    f32x4 operator*(f32x4 rhs) const;
    f32x4& operator*=(f32x4 rhs);
    f32x4 operator/(f32x4 rhs) const;
    f32x4 operator&(f32x4 rhs) const;
    f32x4 operator|(f32x4 rhs) const;
    f32x4 operator^(f32x4 rhs) const;
    f32x4 operator-() const;
    f32x4 operator~() const;
    bool operator==(const f32x4& rhs) const;
};

} // namespace tiny_skia::wide
