// Port of tiny-skia/src/wide/u16x16_t.rs

#pragma once
#include <array>
#include <cstdint>
#include <algorithm>

namespace tiny_skia::wide {

// The Rust original marks every method `#[inline]` and its own comment says the
// performance "plummets" without it: this type is the inner loop of the lowp
// raster pipeline, called several times per 16-pixel stage. The bodies therefore
// live in the header, matching Rust. Keeping them in a `.cpp` made every
// operator a real function call and was the single largest source of the
// render-time gap against the reference.
struct u16x16 {
    std::array<uint16_t, 16> v{};
    u16x16() = default;
    explicit u16x16(std::array<uint16_t, 16> a) : v(a) {}

    static u16x16 splat(uint16_t n) {
        u16x16 r;
        for (int i = 0; i < 16; ++i) r.v[i] = n;
        return r;
    }

    const std::array<uint16_t, 16>& as_slice() const { return v; }
    std::array<uint16_t, 16>& as_slice_mut() { return v; }

    u16x16 min(const u16x16& rhs) const {
        u16x16 r;
        for (int i = 0; i < 16; ++i) r.v[i] = std::min(v[i], rhs.v[i]);
        return r;
    }

    u16x16 max(const u16x16& rhs) const {
        u16x16 r;
        for (int i = 0; i < 16; ++i) r.v[i] = std::max(v[i], rhs.v[i]);
        return r;
    }

    u16x16 cmp_le(const u16x16& rhs) const {
        u16x16 r;
        for (int i = 0; i < 16; ++i) r.v[i] = v[i] <= rhs.v[i] ? uint16_t(0xFFFF) : uint16_t(0);
        return r;
    }

    u16x16 blend(u16x16 t, u16x16 e) const {
        return (t & *this) | (e & ~(*this));
    }

    u16x16 operator+(u16x16 rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] + rhs.v[i]); return r;
    }
    u16x16 operator-(u16x16 rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] - rhs.v[i]); return r;
    }
    u16x16 operator*(u16x16 rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] * rhs.v[i]); return r;
    }
    u16x16 operator/(u16x16 rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] / rhs.v[i]); return r;
    }
    u16x16 operator&(u16x16 rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] & rhs.v[i]); return r;
    }
    u16x16 operator|(u16x16 rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] | rhs.v[i]); return r;
    }
    u16x16 operator~() const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(~v[i]); return r;
    }
    u16x16 operator>>(int rhs) const {
        u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] >> rhs); return r;
    }

    bool operator==(const u16x16&) const = default;
};

} // namespace tiny_skia::wide
