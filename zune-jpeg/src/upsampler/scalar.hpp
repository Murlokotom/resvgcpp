// Port of zune-jpeg-0.5.15/src/upsampler/scalar.rs
//
// C++ deviation: Rust takes slices (`&[i16]`), the port takes pointer + length
// pairs so callers can pass sub-ranges without constructing `std::span`.
#pragma once

#include <cstddef>
#include <cstdint>

namespace zune_jpeg::upsampler {

void upsample_horizontal(const int16_t* input, size_t input_len, const int16_t* ref,
                         size_t ref_len, const int16_t* in_near, size_t in_near_len,
                         int16_t* scratch, size_t scratch_len, int16_t* output,
                         size_t output_len);

void upsample_vertical(const int16_t* input, size_t input_len, const int16_t* in_near,
                       size_t in_near_len, const int16_t* in_far, size_t in_far_len,
                       int16_t* scratch, size_t scratch_len, int16_t* output,
                       size_t output_len);

void upsample_hv(const int16_t* input, size_t input_len, const int16_t* in_near,
                 size_t in_near_len, const int16_t* in_far, size_t in_far_len, int16_t* scratch,
                 size_t scratch_len, int16_t* output, size_t output_len);

void upsample_generic(const int16_t* input, size_t input_len, const int16_t* in_near,
                      size_t in_near_len, const int16_t* in_far, size_t in_far_len,
                      int16_t* scratch, size_t scratch_len, int16_t* output, size_t output_len);

} // namespace zune_jpeg::upsampler
