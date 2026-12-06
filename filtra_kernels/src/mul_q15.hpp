// Port of filtra_kernels/src/mul_q15.rs
//
// C++ deviation: Rust implements `mul_q15` three times, once per SIMD level,
// all `#[inline(always)]`; this port has a single scalar backend (see
// simd.hpp), so the SSE2/AVX2 `pmulhrsw` sequence and the generic fallback
// reduce to the same expression. It stays `inline` because it sits in the inner
// loop of the blur kernel, exactly where Rust forces inlining.

#pragma once

#include "simd.hpp"

namespace filtra_kernels {

/// The product of signed Q15 numbers, rounded to nearest.
///
/// `-32768 * -32768` overflows, with a result that depends on the level, so
/// callers must avoid it. The low 16 bits are kept, so the result wraps, as
/// `_mm256_mulhrs_epi16` does.
inline i16x16 mul_q15(const i16x16& a, const i16x16& b) {
    i16x16 r;
    for (size_t i = 0; i < 16; i += 1) {
        const int32_t product =
            (static_cast<int32_t>(a.v[i]) * static_cast<int32_t>(b.v[i]) + (1 << 14)) >> 15;
        r.v[i] = static_cast<int16_t>(product);
    }
    return r;
}

} // namespace filtra_kernels
