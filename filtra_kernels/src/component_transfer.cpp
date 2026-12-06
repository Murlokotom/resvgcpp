// Port of filtra_kernels/src/component_transfer.rs

#include "component_transfer.hpp"

#include "simd.hpp"

namespace filtra_kernels {

namespace {

std::array<f32x8, 2> region_values(std::span<const std::array<float, 2>> regions,
                                   const f32x8& region) {
    if (regions.size() == 1) {
        return {f32x8::splat(regions[0][0]), f32x8::splat(regions[0][1])};
    }

    f32x8 starts;
    f32x8 ends;
    const i32x8 indices = to_int<i32x8>(region);

    for (size_t i = 0; i < 8; i += 1) {
        const auto& [start, end] = regions[static_cast<size_t>(indices.v[i])];
        starts.v[i] = start;
        ends.v[i] = end;
    }

    return {starts, ends};
}

} // namespace

void component_transfer(const Source& src, const Target& dst,
                        const std::array<std::span<const std::array<float, 2>>, 4>& functions) {
    const f32x8 opaque = f32x8::splat(255.0f);

    const auto remap = [&](const f32x8& value, const f32x8& alpha,
                           std::span<const std::array<float, 2>> regions) {
        const float count = static_cast<float>(regions.size());
        // A quotient of whole numbers is exact on a region boundary, so values on one don't
        // fall into the region before it.
        const f32x8 position = value * f32x8::splat(count) / alpha;
        const f32x8 region = floor(min(position, f32x8::splat(count - 1.0f)));
        const auto [start, end] = region_values(regions, region);

        return mul_add(position - region, end - start, start);
    };

    for_each_pixel_chunk<1>(std::array<Source, 1>{src}, dst,
                            [&](const std::array<const uint8_t*, 1>& chunks, uint8_t* output) {
                                const auto [r, g, b, a] = unpack(chunks[0]);
                                const f32x8 divisor = max(a, f32x8::splat(1.0f));
                                const std::array<f32x8, 4> remapped{
                                    remap(r, divisor, functions[0]),
                                    remap(g, divisor, functions[1]),
                                    remap(b, divisor, functions[2]),
                                    remap(a, opaque, functions[3]),
                                };

                                pack(premultiply(remapped), output);
                            });
}

} // namespace filtra_kernels
