// Port of tiny-skia/src/wide/u16x16_t.rs

#pragma once
#include <array>
#include <cstdint>
#include <algorithm>

namespace tiny_skia::wide {
struct u16x16 {
    std::array<uint16_t, 16> v{};
    u16x16() = default;
    explicit u16x16(std::array<uint16_t, 16> a) : v(a) {}
    static u16x16 splat(uint16_t n);
    const std::array<uint16_t, 16>& as_slice() const { return v; }
    std::array<uint16_t, 16>& as_slice_mut() { return v; }
    u16x16 min(const u16x16& rhs) const;
    u16x16 max(const u16x16& rhs) const;
    u16x16 cmp_le(const u16x16& rhs) const;
    u16x16 blend(u16x16 t, u16x16 e) const;
    u16x16 operator+(u16x16 rhs) const;
    u16x16 operator-(u16x16 rhs) const;
    u16x16 operator*(u16x16 rhs) const;
    u16x16 operator/(u16x16 rhs) const;
    u16x16 operator&(u16x16 rhs) const;
    u16x16 operator|(u16x16 rhs) const;
    u16x16 operator~() const;
    u16x16 operator>>(int rhs) const;
    bool operator==(const u16x16&) const = default;
};
} // namespace tiny_skia::wide
