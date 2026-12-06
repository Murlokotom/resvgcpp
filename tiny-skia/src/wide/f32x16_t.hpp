// Port of tiny-skia/src/wide/f32x16_t.rs

#pragma once
#include <bit>
#include <cstdint>

#include "f32x8_t.hpp"
#include "u16x16_t.hpp"

namespace tiny_skia::wide {

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp.
struct f32x16 {
    f32x8 lo, hi;
    f32x16() = default;
    f32x16(f32x8 l, f32x8 h) : lo(l), hi(h) {}
    static f32x16 splat(float n) { return f32x16(f32x8::splat(n), f32x8::splat(n)); }

    f32x16 abs() const {
        // `abs_f32` is a local helper in the Rust file.
        auto abs_f32 = [](float x) {
            return std::bit_cast<float>(std::bit_cast<uint32_t>(x) & 0x7fffffffu);
        };
        auto a0 = lo;
        auto a1 = hi;
        for (int i=0;i<4;++i) { a0.lo.v[i]=abs_f32(a0.lo.v[i]); a0.hi.v[i]=abs_f32(a0.hi.v[i]); a1.lo.v[i]=abs_f32(a1.lo.v[i]); a1.hi.v[i]=abs_f32(a1.hi.v[i]); }
        return f32x16(a0, a1);
    }

    f32x16 cmp_gt(const f32x16& rhs) const { return f32x16(lo.cmp_gt(rhs.lo), hi.cmp_gt(rhs.hi)); }
    f32x16 blend(f32x16 t, f32x16 f) const { return f32x16(lo.blend(t.lo, f.lo), hi.blend(t.hi, f.hi)); }
    f32x16 normalize() const { return f32x16(lo.normalize(), hi.normalize()); }

    f32x16 floor() const {
        auto roundtrip = round();
        return roundtrip - roundtrip.cmp_gt(*this).blend(f32x16::splat(1.0f), f32x16::splat(0.0f));
    }

    f32x16 sqrt() const { return f32x16(lo.sqrt(), hi.sqrt()); }
    f32x16 round() const { return f32x16(lo.round(), hi.round()); }

    void save_to_u16x16(u16x16* dst) const {
        // Do not use to_i32x8, because it involves rounding, and Skia cast's without it.
        dst->v[0] = static_cast<uint16_t>(lo.lo.v[0]);
        dst->v[1] = static_cast<uint16_t>(lo.lo.v[1]);
        dst->v[2] = static_cast<uint16_t>(lo.lo.v[2]);
        dst->v[3] = static_cast<uint16_t>(lo.lo.v[3]);
        dst->v[4] = static_cast<uint16_t>(lo.hi.v[0]);
        dst->v[5] = static_cast<uint16_t>(lo.hi.v[1]);
        dst->v[6] = static_cast<uint16_t>(lo.hi.v[2]);
        dst->v[7] = static_cast<uint16_t>(lo.hi.v[3]);
        dst->v[8] = static_cast<uint16_t>(hi.lo.v[0]);
        dst->v[9] = static_cast<uint16_t>(hi.lo.v[1]);
        dst->v[10] = static_cast<uint16_t>(hi.lo.v[2]);
        dst->v[11] = static_cast<uint16_t>(hi.lo.v[3]);
        dst->v[12] = static_cast<uint16_t>(hi.hi.v[0]);
        dst->v[13] = static_cast<uint16_t>(hi.hi.v[1]);
        dst->v[14] = static_cast<uint16_t>(hi.hi.v[2]);
        dst->v[15] = static_cast<uint16_t>(hi.hi.v[3]);
    }

    f32x16 operator+(f32x16 rhs) const { return f32x16(lo + rhs.lo, hi + rhs.hi); }
    f32x16 operator-(f32x16 rhs) const { return f32x16(lo - rhs.lo, hi - rhs.hi); }
    f32x16 operator*(f32x16 rhs) const { return f32x16(lo * rhs.lo, hi * rhs.hi); }
};
} // namespace tiny_skia::wide
