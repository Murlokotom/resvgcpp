// Port of zune-jpeg-0.5.15/src/worker.rs

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "colorspace.hpp"
#include "components.hpp"
#include "errors.hpp"

namespace zune_jpeg {

/// Port of `MAX_COMPONENTS` as a sample pointer array size.
constexpr size_t WORKER_MAX_COMPONENTS = 4;

/// Port of `ColorConvert16Ptr`: one row of 16 YCbCr pixels to the output buffer.
using ColorConvert16Ptr = void (*)(const int16_t* y, const int16_t* cb, const int16_t* cr,
                                   uint8_t* output, size_t* pos);

/// Port of `worker::color_convert`.
std::optional<bool> color_convert(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& unprocessed,
                                 ColorConvert16Ptr color_convert_16,
                                 const zune_core::ColorSpace& input_colorspace,
                                 const zune_core::ColorSpace& output_colorspace, uint8_t* output,
                                 size_t output_len, size_t width, size_t padded_width,
                                 DecodeErrors* err);

/// Port of `worker::upsample`.
std::optional<bool> upsample(Components& component, size_t mcu_height, size_t i,
                             int16_t* upsampler_scratch_space, size_t scratch_len,
                             bool has_vertical_sample, DecodeErrors* err);

} // namespace zune_jpeg
