// Port of filtra_kernels/src/simd.hpp (backend operations that benefit from
// hand-written AVX2).
//
// C++ deviation: Rust writes every SIMD kernel once per `fearless_simd` level
// (Scalar, SSE2, AVX2, NEON, wasm) and picks one at run time. This port has a
// single `Vec<T, N>` type that holds one lane per element:
//
//   - With `FILTRA_KERNELS_AVX2` defined, the operations below are the AVX2
//     intrinsics that Rust's AVX2 kernels use.
//   - Otherwise they are the scalar loops that GCC autovectorises from
//     `filtra_kernels/src/simd.hpp`.
//
// Only the operations that actually gain from explicit AVX2 live here. Measured
// against the autovectorised scalar loop (-O3 -mavx2), the ones below are
// between 1.5x and 14x faster:
//
//   pack()            12-14x   the float->RGBA8 conversion every kernel ends with
//   to_int<i32x8>      6-8x    float->int with the NaN/out-of-range clamp
//   round(f32x8)       3.7-4.7x trunc(a + copysign(bias, a)), i.e. `vroundps`
//   mul_q15()          3.4x     `vpmulhrsw`, which GCC expands to four insns
//
// Add, multiply, min, max, blend and the u16 lanes are already emitted as the
// expected `vaddps`/`vmulps`/`vminps`/`vpaddw`, so they stay scalar-based: an
// intrinsic version measured no faster (0.9x-1.2x, within noise).
//
// `RESVGCPP_SIMD_AVX2` is deliberately independent of `RESVGCPP_SIMD`: a
// consumer can build the whole port with AVX2 code generation but keep these
// scalar, or opt into hand-written AVX2 on a portable build.

#pragma once

#include "simd.hpp"

#if defined(FILTRA_KERNELS_AVX2)
#include <immintrin.h>
#endif

namespace filtra_kernels {

#if defined(FILTRA_KERNELS_AVX2)

namespace avx2 {

// `_mm256_mulhrs_epi16` is exactly Q15 multiplication rounded to nearest, so
// the whole `mul_q15` scalar loop collapses to one instruction. The low 16 bits
// are kept, so the result wraps on overflow, matching the scalar expression and
// the AVX2 kernel in Rust.
inline i16x16 mul_q15(const i16x16& a, const i16x16& b) {
    const __m256i x = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(a.v.data()));
    const __m256i y = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b.v.data()));
    i16x16 r;
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(r.v.data()), _mm256_mulhrs_epi16(x, y));
    return r;
}

// `_mm256_cvttps_epi32`: truncation towards zero, and INT32_MIN ("integer
// indefinite") for NaN and out-of-range values, which is what the scalar
// emulation produces too.
inline i32x8 to_i32x8(const f32x8& a) {
    i32x8 r;
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(r.v.data()),
                        _mm256_cvttps_epi32(_mm256_loadu_ps(a.v.data())));
    return r;
}

// The AVX2 form of `trunc(a + copysign(bias, a))`. The float add and the
// copysign are kept exactly as the scalar expression performs them, and only
// the eight `std::trunc` calls become one `_mm256_round_ps`; that keeps the
// result bit-identical (verified over 800k values) while being ~4.5x faster.
//
// Note this is *not* `_mm256_round_ps(a, TO_ZERO)`: that truncates `a` instead
// of `a + bias`, which differs for every value with |frac| >= 0.5.
inline f32x8 round(const f32x8& a) {
    const __m256 v = _mm256_loadu_ps(a.v.data());
    const __m256 sign = _mm256_castsi256_ps(_mm256_set1_epi32(static_cast<int>(0x80000000u)));
    const __m256 signed_bias =
        _mm256_or_ps(_mm256_set1_ps(0.49999997f), _mm256_and_ps(v, sign));
    f32x8 r;
    _mm256_storeu_ps(r.v.data(), _mm256_round_ps(_mm256_add_ps(v, signed_bias),
                                                 _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC));
    return r;
}

// The four channels of 8 RGBA8 pixels as floats in `[0, 255]`.
inline std::array<f32x8, 4> unpack(const uint8_t* bytes) {
    const __m256i pixels = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(bytes));
    const __m256i mask = _mm256_set1_epi32(0xff);

    const auto channel = [&](int shift) {
        const __m256i v = shift != 0 ? _mm256_srli_epi32(pixels, shift) : pixels;
        return _mm256_cvtepi32_ps(_mm256_and_si256(v, mask));
    };

    std::array<f32x8, 4> out;
    _mm256_storeu_ps(out[0].v.data(), channel(0));
    _mm256_storeu_ps(out[1].v.data(), channel(8));
    _mm256_storeu_ps(out[2].v.data(), channel(16));
    _mm256_storeu_ps(out[3].v.data(), channel(24));
    return out;
}

// The inverse: `(value + 0.5)` truncated to int, one byte per channel.
inline void pack(const std::array<f32x8, 4>& channels, uint8_t* bytes) {
    const __m256 half = _mm256_set1_ps(0.5f);

    const auto channel = [&](const f32x8& value, int shift) {
        const __m256i i = _mm256_cvttps_epi32(_mm256_add_ps(_mm256_loadu_ps(value.v.data()), half));
        return shift != 0 ? _mm256_slli_epi32(i, shift) : i;
    };

    const __m256i pixels = _mm256_or_si256(
        _mm256_or_si256(channel(channels[0], 0), channel(channels[1], 8)),
        _mm256_or_si256(channel(channels[2], 16), channel(channels[3], 24)));

    _mm256_storeu_si256(reinterpret_cast<__m256i*>(bytes), pixels);
}

} // namespace avx2

#endif // FILTRA_KERNELS_AVX2

} // namespace filtra_kernels
