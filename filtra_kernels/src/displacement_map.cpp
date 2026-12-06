// Port of filtra_kernels/src/displacement_map.rs

#include "displacement_map.hpp"

#include "simd.hpp"

namespace filtra_kernels {

void displacement_map(const Source& src, const Source& map, const Target& dst,
                      const std::array<float, 2>& scale_,
                      const std::array<filtra_types::ColorChannel, 2>& channels) {
    // An infinite scale would make a channel of one half displace by NaN.
    const auto clamp_scale = [](float value) {
        return f32x8::splat(std::clamp(value, -std::numeric_limits<float>::max(),
                                       std::numeric_limits<float>::max()));
    };
    const f32x8 scale_x = clamp_scale(scale_[0]);
    const f32x8 scale_y = clamp_scale(scale_[1]);
    const size_t channel_x = static_cast<size_t>(channels[0]);
    const size_t channel_y = static_cast<size_t>(channels[1]);

    f32x8 lanes;
    for (size_t i = 0; i < 8; i += 1) {
        lanes.v[i] = static_cast<float>(i);
    }

    const std::array<filtra_core::IntRect, 1> rects{map.rect()};
    for_each_segment(dst, rects, [&](int32_t y, int32_t x0, int32_t x1,
                                     std::span<uint8_t> output) {
        const f32x8 pixel_y = f32x8::splat(static_cast<float>(y));

        const std::array<std::span<const uint8_t>, 1> chunks{map.row_or_empty(y, x0, x1)};

        for_each_chunk<1>(chunks, output,
                          [&](size_t i, const std::array<const uint8_t*, 1>& chunk,
                              uint8_t* out) {
                              const auto pixel_channels = unpremultiply(unpack(chunk[0]));
                              const f32x8 pixel_x =
                                  lanes + f32x8::splat(static_cast<float>(x0 + 8 * static_cast<int32_t>(i)));
                              // Rounding the displacement half away from zero treats both
                              // directions alike, so that flipping an axis mirrors the result.
                              const auto source = [&](const f32x8& scale, size_t channel,
                                                      const f32x8& pixel) {
                                  const f32x8 displacement =
                                      scale * (pixel_channels[channel] - f32x8::splat(0.5f));
                                  return to_int<i32x8>(round(displacement) + pixel);
                              };
                              const i32x8 source_x = source(scale_x, channel_x, pixel_x);
                              const i32x8 source_y = source(scale_y, channel_y, pixel_y);

                              for (size_t p = 0; p < 8; p += 1) {
                                  const auto pixel = src.pixel(source_x.v[p], source_y.v[p]);

                                  if (pixel.has_value()) {
                                      std::memcpy(out + p * 4, pixel->data(), 4);
                                  } else {
                                      std::memset(out + p * 4, 0, 4);
                                  }
                              }
                          });
    });
}

} // namespace filtra_kernels
