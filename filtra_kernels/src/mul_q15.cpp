// Port of filtra_kernels/src/mul_q15.rs

#include "mul_q15.hpp"

namespace filtra_kernels {

i16x16 mul_q15(const i16x16& a, const i16x16& b) {
    i16x16 r;

    // `_mm256_mulhrs_epi16`, which the dispatched AVX2 kernel uses: the rounded product keeps
    // the low 16 bits, so it wraps on overflow.
    for (size_t i = 0; i < 16; i += 1) {
        const int32_t product =
            (static_cast<int32_t>(a.v[i]) * static_cast<int32_t>(b.v[i]) + (1 << 14)) >> 15;
        r.v[i] = static_cast<int16_t>(product);
    }

    return r;
}

} // namespace filtra_kernels
