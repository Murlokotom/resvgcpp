#include "u32x4_t.hpp"

namespace tiny_skia::wide {

u32x4 u32x4::cmp_eq(u32x4 rhs) const {
    return u32x4({
        v[0] == rhs.v[0] ? 0xFFFFFFFFu : 0u,
        v[1] == rhs.v[1] ? 0xFFFFFFFFu : 0u,
        v[2] == rhs.v[2] ? 0xFFFFFFFFu : 0u,
        v[3] == rhs.v[3] ? 0xFFFFFFFFu : 0u,
    });
}

u32x4 u32x4::shl(int rhs) const {
    uint32_t u = static_cast<uint32_t>(rhs);
    return u32x4({v[0] << u, v[1] << u, v[2] << u, v[3] << u});
}

u32x4 u32x4::shr(int rhs) const {
    uint32_t u = static_cast<uint32_t>(rhs);
    return u32x4({v[0] >> u, v[1] >> u, v[2] >> u, v[3] >> u});
}

u32x4 u32x4::operator~() const {
    return u32x4({~v[0], ~v[1], ~v[2], ~v[3]});
}

u32x4 u32x4::operator+(u32x4 rhs) const {
    return u32x4({v[0] + rhs.v[0], v[1] + rhs.v[1], v[2] + rhs.v[2], v[3] + rhs.v[3]});
}

u32x4 u32x4::operator&(u32x4 rhs) const {
    return u32x4({v[0] & rhs.v[0], v[1] & rhs.v[1], v[2] & rhs.v[2], v[3] & rhs.v[3]});
}

u32x4 u32x4::operator|(u32x4 rhs) const {
    return u32x4({v[0] | rhs.v[0], v[1] | rhs.v[1], v[2] | rhs.v[2], v[3] | rhs.v[3]});
}

} // namespace tiny_skia::wide

