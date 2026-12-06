// Port of zune-jpeg-0.5.15/src/color_convert/scalar.rs

#pragma once

#include <cstddef>
#include <cstdint>

namespace zune_jpeg::color_convert_scalar {

/// Port of `ycbcr_to_rgba_inner_16_scalar<BGRA>`: 16 pixels of YCbCr -> RGBA.
void ycbcr_to_rgba_inner_16_scalar(bool bgra, const int16_t y[16], const int16_t cb[16],
                                   const int16_t cr[16], uint8_t* output, size_t* pos);

/// Port of `ycbcr_to_rgb_inner_16_scalar<BGRA>`: 16 pixels of YCbCr -> RGB.
void ycbcr_to_rgb_inner_16_scalar(bool bgra, const int16_t y[16], const int16_t cb[16],
                                  const int16_t cr[16], uint8_t* output, size_t* pos);

/// Port of `ycbcr_to_grayscale`.
void ycbcr_to_grayscale(const int16_t* y, size_t y_len, size_t width, size_t padded_width,
                        uint8_t* output, size_t output_len);

} // namespace zune_jpeg::color_convert_scalar
