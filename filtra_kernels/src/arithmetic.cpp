// Port of filtra_kernels/src/arithmetic.rs

#include "arithmetic.hpp"

#include "simd.hpp"

namespace filtra_kernels {

void arithmetic(const std::array<Source, 2>& inputs, const Target& dst,
                const std::array<float, 4>& k) {
    const f32x8 k1 = f32x8::splat(k[0] / 255.0f);
    const f32x8 k2 = f32x8::splat(k[1]);
    const f32x8 k3 = f32x8::splat(k[2]);
    const f32x8 k4 = f32x8::splat(k[3] * 255.0f);

    const auto formula = [&](const f32x8& i1, const f32x8& i2) {
        return mul_add(k1 * i1, i2, mul_add(k2, i1, mul_add(k3, i2, k4)));
    };

    for_each_pixel_chunk<2>(inputs, dst,
                            [&](const std::array<const uint8_t*, 2>& chunks, uint8_t* output) {
                                const auto [sr, sg, sb, sa] = unpack(chunks[0]);
                                const auto [br, bg, bb, ba] = unpack(chunks[1]);
                                const f32x8 alpha =
                                    max(min(formula(sa, ba), f32x8::splat(255.0f)),
                                        f32x8::splat(0.0f));
                                const auto color = [&](const f32x8& i1, const f32x8& i2) {
                                    return max(min(formula(i1, i2), alpha), f32x8::splat(0.0f));
                                };

                                pack({color(sr, br), color(sg, bg), color(sb, bb), alpha}, output);
                            });
}

} // namespace filtra_kernels
