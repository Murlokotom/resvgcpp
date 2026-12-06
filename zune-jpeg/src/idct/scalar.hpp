// Port of zune-jpeg-0.5.15/src/idct/scalar.rs

#pragma once

#include <cstddef>
#include <cstdint>

namespace zune_jpeg::idct {

/// Port of `idct_int_1x1`: fills the whole block with the DC term.
void idct_int_1x1(int32_t in_vector[64], int16_t* out_vector, size_t stride);

/// Port of `idct_int`: the full 8x8 integer IDCT (platform-independent path).
void idct_int(int32_t in_vector[64], int16_t* out_vector, size_t stride);

/// Port of `idct4x4`: IDCT for blocks whose only the upper 4x4 is filled.
void idct4x4(int32_t in_vector[64], int16_t* out_vector, size_t stride);

} // namespace zune_jpeg::idct
