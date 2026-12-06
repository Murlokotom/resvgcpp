// Port of filtra_kernels/src/color_matrix.rs

#include "color_matrix.hpp"

#include "simd.hpp"

namespace filtra_kernels {

void color_matrix(const Source& src, const Target& dst, const std::array<float, 20>& matrix) {
    std::array<f32x8, 20> m{};
    for (size_t i = 0; i < 20; i += 1) {
        m[i] = f32x8::splat(matrix[i]);
    }

    const auto transform = [&](size_t channel, const std::array<f32x8, 4>& color) {
        const f32x8* c = &m[channel * 5];
        return mul_add(c[0], color[0],
                       mul_add(c[1], color[1],
                               mul_add(c[2], color[2], mul_add(c[3], color[3], c[4]))));
    };

    for_each_pixel_chunk<1>(std::array<Source, 1>{src}, dst,
                            [&](const std::array<const uint8_t*, 1>& chunks, uint8_t* output) {
                                const auto color = unpremultiply(unpack(chunks[0]));
                                const std::array<f32x8, 4> transformed{
                                    transform(0, color), transform(1, color),
                                    transform(2, color), transform(3, color)};

                                pack(premultiply(transformed), output);
                            });
}

} // namespace filtra_kernels
