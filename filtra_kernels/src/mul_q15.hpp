// Port of filtra_kernels/src/mul_q15.hpp.

#pragma once

#include "simd.hpp"

namespace filtra_kernels {

/// The product of signed Q15 numbers, rounded to nearest.
i16x16 mul_q15(const i16x16& a, const i16x16& b);

} // namespace filtra_kernels