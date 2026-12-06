// Port of filtra_kernels/src/mul_q15.rs
//
// C++ deviation: Rust implements `mul_q15` once per SIMD level, all
// `#[inline(always)]`; the scalar fallback is the expression below and the AVX2
// level is `_mm256_mulhrs_epi16`. Both live in `simd_avx2.hpp`, which selects
// between them with `FILTRA_KERNELS_AVX2`.

#pragma once

#include "simd.hpp"

namespace filtra_kernels {

/// The product of signed Q15 numbers, rounded to nearest.
///
/// `-32768 * -32768` overflows, with a result that depends on the level, so
/// callers must avoid it. The low 16 bits are kept, so the result wraps, as
/// `_mm256_mulhrs_epi16` does.
inline i16x16 mul_q15(const i16x16& a, const i16x16& b) {
#if defined(FILTRA_KERNELS_AVX2)
    return avx2::mul_q15(a, b);
#else
    i16x16 r;
    for (size_t i = 0; i < 16; i += 1) {
        const int32_t product =
            (static_cast<int32_t>(a.v[i]) * static_cast<int32_t>(b.v[i]) + (1 << 14)) >> 15;
        r.v[i] = static_cast<int16_t>(product);
    }
    return r;
#endif
}

} // namespace filtra_kernels
