// Port of filtra_kernels/src/alpha.rs

#include "alpha.hpp"

#include "simd.hpp"

#include <array>

namespace filtra_kernels {

void alpha(const Source& src, const Target& dst) {
    constexpr uint32_t ALPHA_MASK = 0xff000000u;

    for_each_pixel_chunk<1>(std::array<Source, 1>{src}, dst,
                            [](const std::array<const uint8_t*, 1>& chunks, uint8_t* output) {
                                const u32x8 pixels = bitcast<u32x8>(u8x32::from_slice(chunks[0]));
                                const u32x8 masked = pixels & u32x8::splat(ALPHA_MASK);
                                bitcast<u8x32>(masked).store_slice(output);
                            });
}

} // namespace filtra_kernels
