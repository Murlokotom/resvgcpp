// Port of tiny-skia/src/wide/u32x4_t.rs

#pragma once

#include <array>
#include <cstdint>

namespace tiny_skia::wide {

struct u32x4 {
    std::array<uint32_t, 4> v{};

    u32x4() = default;
    explicit u32x4(std::array<uint32_t, 4> a) : v(a) {}

    static u32x4 splat(uint32_t n) { return u32x4({n, n, n, n}); }

    u32x4 cmp_eq(u32x4 rhs) const;
    u32x4 shl(int rhs) const;
    u32x4 shr(int rhs) const;

    u32x4 operator~() const;
    u32x4 operator+(u32x4 rhs) const;
    u32x4 operator&(u32x4 rhs) const;
    u32x4 operator|(u32x4 rhs) const;

    bool operator==(const u32x4&) const = default;
};

} // namespace tiny_skia::wide
