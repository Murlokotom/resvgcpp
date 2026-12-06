// Port of tiny-skia/src/wide/u32x4_t.rs

#pragma once

#include <array>
#include <cstdint>

namespace tiny_skia::wide {

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp.
struct u32x4 {
    std::array<uint32_t, 4> v{};

    u32x4() = default;
    explicit u32x4(std::array<uint32_t, 4> a) : v(a) {}

    static u32x4 splat(uint32_t n) { return u32x4({n, n, n, n}); }

    u32x4 cmp_eq(u32x4 rhs) const {
        return u32x4({
            v[0] == rhs.v[0] ? 0xFFFFFFFFu : 0u,
            v[1] == rhs.v[1] ? 0xFFFFFFFFu : 0u,
            v[2] == rhs.v[2] ? 0xFFFFFFFFu : 0u,
            v[3] == rhs.v[3] ? 0xFFFFFFFFu : 0u,
        });
    }

    u32x4 shl(int rhs) const {
        uint32_t u = static_cast<uint32_t>(rhs);
        return u32x4({v[0] << u, v[1] << u, v[2] << u, v[3] << u});
    }

    u32x4 shr(int rhs) const {
        uint32_t u = static_cast<uint32_t>(rhs);
        return u32x4({v[0] >> u, v[1] >> u, v[2] >> u, v[3] >> u});
    }

    u32x4 operator~() const {
        return u32x4({~v[0], ~v[1], ~v[2], ~v[3]});
    }

    u32x4 operator+(u32x4 rhs) const {
        return u32x4({v[0] + rhs.v[0], v[1] + rhs.v[1], v[2] + rhs.v[2], v[3] + rhs.v[3]});
    }

    u32x4 operator&(u32x4 rhs) const {
        return u32x4({v[0] & rhs.v[0], v[1] & rhs.v[1], v[2] & rhs.v[2], v[3] & rhs.v[3]});
    }

    u32x4 operator|(u32x4 rhs) const {
        return u32x4({v[0] | rhs.v[0], v[1] | rhs.v[1], v[2] | rhs.v[2], v[3] | rhs.v[3]});
    }

    bool operator==(const u32x4&) const = default;
};

} // namespace tiny_skia::wide
