// Port of tiny-skia/src/wide/f32x4_t.rs

#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#if defined(__SSE4_1__)
#include <smmintrin.h>
#endif

#include "i32x4_t.hpp"
#include "u32x4_t.hpp"

namespace tiny_skia::wide {

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp.

// `generic_bit_blend` and `FasterMinMax` live in `mod.rs` upstream; here they
// are defined once, in this header, because `mod.hpp` includes every type and
// a type header cannot include `mod.hpp` back.
template <typename T>
inline T generic_bit_blend(T mask, T y, T n) {
    return n ^ ((n ^ y) & mask);
}

inline uint32_t f32_bits(float f) { return std::bit_cast<uint32_t>(f); }
inline float f32_from_bits(uint32_t u) { return std::bit_cast<float>(u); }
inline float all_bits_f32() { return f32_from_bits(0xFFFFFFFFu); }
struct FasterMinMax {
    static float min(float a, float b) { return b < a ? b : a; }
    static float max(float a, float b) { return a < b ? b : a; }
};

struct f32x4 {
    std::array<float, 4> v{};

    f32x4() = default;
    explicit f32x4(std::array<float, 4> a) : v(a) {}

    static f32x4 splat(float n) { return f32x4({n, n, n, n}); }

    f32x4 floor() const {
        // scalar fallback as in Rust
        auto roundtrip = trunc_int().to_f32x4();
        auto mask = roundtrip.cmp_gt(*this); // 0xFFFFFFFF where roundtrip > self
        auto one = f32x4::splat(1.0f);
        auto zero = f32x4::splat(0.0f);
        return roundtrip - mask.blend(one, zero);
    }

    f32x4 abs() const {
        return f32x4({
            f32_from_bits(f32_bits(v[0]) & 0x7FFFFFFFu),
            f32_from_bits(f32_bits(v[1]) & 0x7FFFFFFFu),
            f32_from_bits(f32_bits(v[2]) & 0x7FFFFFFFu),
            f32_from_bits(f32_bits(v[3]) & 0x7FFFFFFFu),
        });
    }

    f32x4 max(f32x4 rhs) const {
        return f32x4({
            FasterMinMax::max(v[0], rhs.v[0]),
            FasterMinMax::max(v[1], rhs.v[1]),
            FasterMinMax::max(v[2], rhs.v[2]),
            FasterMinMax::max(v[3], rhs.v[3]),
        });
    }

    f32x4 min(f32x4 rhs) const {
        return f32x4({
            FasterMinMax::min(v[0], rhs.v[0]),
            FasterMinMax::min(v[1], rhs.v[1]),
            FasterMinMax::min(v[2], rhs.v[2]),
            FasterMinMax::min(v[3], rhs.v[3]),
        });
    }

    f32x4 cmp_eq(f32x4 rhs) const {
        return f32x4({
            v[0] == rhs.v[0] ? all_bits_f32() : 0.0f,
            v[1] == rhs.v[1] ? all_bits_f32() : 0.0f,
            v[2] == rhs.v[2] ? all_bits_f32() : 0.0f,
            v[3] == rhs.v[3] ? all_bits_f32() : 0.0f,
        });
    }

    f32x4 cmp_ne(f32x4 rhs) const {
        return f32x4({
            v[0] != rhs.v[0] ? all_bits_f32() : 0.0f,
            v[1] != rhs.v[1] ? all_bits_f32() : 0.0f,
            v[2] != rhs.v[2] ? all_bits_f32() : 0.0f,
            v[3] != rhs.v[3] ? all_bits_f32() : 0.0f,
        });
    }

    f32x4 cmp_ge(f32x4 rhs) const {
        return f32x4({
            v[0] >= rhs.v[0] ? all_bits_f32() : 0.0f,
            v[1] >= rhs.v[1] ? all_bits_f32() : 0.0f,
            v[2] >= rhs.v[2] ? all_bits_f32() : 0.0f,
            v[3] >= rhs.v[3] ? all_bits_f32() : 0.0f,
        });
    }

    f32x4 cmp_gt(f32x4 rhs) const {
        return f32x4({
            v[0] > rhs.v[0] ? all_bits_f32() : 0.0f,
            v[1] > rhs.v[1] ? all_bits_f32() : 0.0f,
            v[2] > rhs.v[2] ? all_bits_f32() : 0.0f,
            v[3] > rhs.v[3] ? all_bits_f32() : 0.0f,
        });
    }

    f32x4 cmp_le(f32x4 rhs) const {
        return f32x4({
            v[0] <= rhs.v[0] ? all_bits_f32() : 0.0f,
            v[1] <= rhs.v[1] ? all_bits_f32() : 0.0f,
            v[2] <= rhs.v[2] ? all_bits_f32() : 0.0f,
            v[3] <= rhs.v[3] ? all_bits_f32() : 0.0f,
        });
    }

    f32x4 cmp_lt(f32x4 rhs) const {
        return f32x4({
            v[0] < rhs.v[0] ? all_bits_f32() : 0.0f,
            v[1] < rhs.v[1] ? all_bits_f32() : 0.0f,
            v[2] < rhs.v[2] ? all_bits_f32() : 0.0f,
            v[3] < rhs.v[3] ? all_bits_f32() : 0.0f,
        });
    }

    f32x4 blend(f32x4 t, f32x4 f) const {
        // self is mask
        return f32x4({
            f32_from_bits((f32_bits(f.v[0]) & ~f32_bits(v[0])) | (f32_bits(t.v[0]) & f32_bits(v[0]))),
            f32_from_bits((f32_bits(f.v[1]) & ~f32_bits(v[1])) | (f32_bits(t.v[1]) & f32_bits(v[1]))),
            f32_from_bits((f32_bits(f.v[2]) & ~f32_bits(v[2])) | (f32_bits(t.v[2]) & f32_bits(v[2]))),
            f32_from_bits((f32_bits(f.v[3]) & ~f32_bits(v[3])) | (f32_bits(t.v[3]) & f32_bits(v[3]))),
        });
    }

    f32x4 round() const {
#if defined(__SSE4_1__)
        // Rust uses `_mm_round_ps` behind `target_feature = "sse4.1"` and the
        // software sequence below only as its fallback.
        return f32x4(std::bit_cast<std::array<float, 4>>(
            _mm_round_ps(_mm_loadu_ps(v.data()), _MM_FROUND_NO_EXC | _MM_FROUND_TO_NEAREST_INT)));
#else
        // Scalar fallback port of Rust round() in f32x4_t.rs
        f32x4 to_int = f32x4::splat(1.0f / std::numeric_limits<float>::epsilon());
        u32x4 u({f32_bits(v[0]), f32_bits(v[1]), f32_bits(v[2]), f32_bits(v[3])});
        i32x4 e = i32x4({
            static_cast<int32_t>((u.v[0] >> 23) & 0xff),
            static_cast<int32_t>((u.v[1] >> 23) & 0xff),
            static_cast<int32_t>((u.v[2] >> 23) & 0xff),
            static_cast<int32_t>((u.v[3] >> 23) & 0xff),
        });

        i32x4 no_op_magic = i32x4::splat(0x7f + 23);
        f32x4 no_op_mask = std::bit_cast<f32x4>(e.cmp_gt(no_op_magic) | e.cmp_eq(no_op_magic));
        f32x4 no_op_val = *this;

        i32x4 zero_magic = i32x4::splat(0x7f - 1);
        f32x4 zero_mask = std::bit_cast<f32x4>(e.cmp_lt(zero_magic));
        f32x4 zero_val = (*this) * f32x4::splat(0.0f);

        i32x4 i_u({static_cast<int32_t>(u.v[0]), static_cast<int32_t>(u.v[1]),
                   static_cast<int32_t>(u.v[2]), static_cast<int32_t>(u.v[3])});
        f32x4 neg_bit = std::bit_cast<f32x4>(i_u.cmp_lt(i32x4::splat(0)));
        f32x4 x = neg_bit.blend(-(*this), *this);
        f32x4 y = x + to_int - to_int - x;
        y = y.cmp_gt(f32x4::splat(0.5f)).blend(
            y + x - f32x4::splat(-1.0f),
            y.cmp_lt(f32x4::splat(-0.5f)).blend(y + x + f32x4::splat(1.0f), y + x)
        );
        y = neg_bit.blend(-y, y);

        return no_op_mask.blend(no_op_val, zero_mask.blend(zero_val, y));
#endif
    }

    i32x4 round_int() const {
#if defined(__SSE2__)
        // Rust's SSE2 branch is `_mm_cvtps_epi32`; the C++ cast below is its
        // fallback and is not the same for NaN or out-of-range values, which
        // the Rust source says does not matter because Skia behaves the same.
        return i32x4(std::bit_cast<std::array<int32_t, 4>>(
            _mm_cvtps_epi32(_mm_loadu_ps(v.data()))));
#else
        f32x4 rounded = round();
        return i32x4({
            static_cast<int32_t>(rounded.v[0]),
            static_cast<int32_t>(rounded.v[1]),
            static_cast<int32_t>(rounded.v[2]),
            static_cast<int32_t>(rounded.v[3]),
        });
#endif
    }

    i32x4 trunc_int() const {
#if defined(__SSE2__)
        return i32x4(std::bit_cast<std::array<int32_t, 4>>(
            _mm_cvttps_epi32(_mm_loadu_ps(v.data()))));
#else
        return i32x4({
            static_cast<int32_t>(v[0]),
            static_cast<int32_t>(v[1]),
            static_cast<int32_t>(v[2]),
            static_cast<int32_t>(v[3]),
        });
#endif
    }

    f32x4 recip_fast() const {
        return f32x4({1.0f / v[0], 1.0f / v[1], 1.0f / v[2], 1.0f / v[3]});
    }

    f32x4 recip_sqrt() const {
        return f32x4({
            1.0f / std::sqrt(v[0]),
            1.0f / std::sqrt(v[1]),
            1.0f / std::sqrt(v[2]),
            1.0f / std::sqrt(v[3]),
        });
    }

    f32x4 sqrt() const {
        return f32x4({std::sqrt(v[0]), std::sqrt(v[1]), std::sqrt(v[2]), std::sqrt(v[3])});
    }

    f32x4 operator+(f32x4 rhs) const { return f32x4({v[0]+rhs.v[0], v[1]+rhs.v[1], v[2]+rhs.v[2], v[3]+rhs.v[3]}); }
    f32x4& operator+=(f32x4 rhs) { *this = *this + rhs; return *this; }
    f32x4 operator-(f32x4 rhs) const { return f32x4({v[0]-rhs.v[0], v[1]-rhs.v[1], v[2]-rhs.v[2], v[3]-rhs.v[3]}); }
    f32x4 operator*(f32x4 rhs) const { return f32x4({v[0]*rhs.v[0], v[1]*rhs.v[1], v[2]*rhs.v[2], v[3]*rhs.v[3]}); }
    f32x4& operator*=(f32x4 rhs) { *this = *this * rhs; return *this; }
    f32x4 operator/(f32x4 rhs) const { return f32x4({v[0]/rhs.v[0], v[1]/rhs.v[1], v[2]/rhs.v[2], v[3]/rhs.v[3]}); }
    f32x4 operator&(f32x4 rhs) const {
        return f32x4({f32_from_bits(f32_bits(v[0])&f32_bits(rhs.v[0])), f32_from_bits(f32_bits(v[1])&f32_bits(rhs.v[1])), f32_from_bits(f32_bits(v[2])&f32_bits(rhs.v[2])), f32_from_bits(f32_bits(v[3])&f32_bits(rhs.v[3]))});
    }
    f32x4 operator|(f32x4 rhs) const {
        return f32x4({f32_from_bits(f32_bits(v[0])|f32_bits(rhs.v[0])), f32_from_bits(f32_bits(v[1])|f32_bits(rhs.v[1])), f32_from_bits(f32_bits(v[2])|f32_bits(rhs.v[2])), f32_from_bits(f32_bits(v[3])|f32_bits(rhs.v[3]))});
    }
    f32x4 operator^(f32x4 rhs) const {
        return f32x4({f32_from_bits(f32_bits(v[0])^f32_bits(rhs.v[0])), f32_from_bits(f32_bits(v[1])^f32_bits(rhs.v[1])), f32_from_bits(f32_bits(v[2])^f32_bits(rhs.v[2])), f32_from_bits(f32_bits(v[3])^f32_bits(rhs.v[3]))});
    }
    f32x4 operator-() const { return f32x4({-v[0], -v[1], -v[2], -v[3]}); }
    f32x4 operator~() const {
        return f32x4({f32_from_bits(~f32_bits(v[0])), f32_from_bits(~f32_bits(v[1])), f32_from_bits(~f32_bits(v[2])), f32_from_bits(~f32_bits(v[3]))});
    }
    bool operator==(const f32x4& rhs) const { return v == rhs.v; }
};

// `i32x4` declares these two in its own header; they need `f32x4` to be
// complete, so they are defined here, after it. Rust has no such split because
// it resolves the cycle through modules.
inline f32x4 i32x4::to_f32x4() const {
    return f32x4({
        static_cast<float>(v[0]),
        static_cast<float>(v[1]),
        static_cast<float>(v[2]),
        static_cast<float>(v[3]),
    });
}

inline f32x4 i32x4::to_f32x4_bitcast() const {
    return std::bit_cast<f32x4>(*this);
}

} // namespace tiny_skia::wide
