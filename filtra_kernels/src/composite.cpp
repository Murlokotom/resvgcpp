// Port of filtra_kernels/src/composite.rs

#include "composite.hpp"

#include "arithmetic.hpp"
#include "simd.hpp"

namespace filtra_kernels {

namespace {

constexpr auto C255 = u16x16::splat(255);

/// The component-wise sum, clamped to 255 per byte.
u8x32 saturating_add(const u8x32& a, const u8x32& b) {
    u8x32 r;
    for (size_t i = 0; i < 32; i += 1) {
        const unsigned v = static_cast<unsigned>(a.v[i]) + static_cast<unsigned>(b.v[i]);
        r.v[i] = static_cast<uint8_t>(v > 255 ? 255 : v);
    }
    return r;
}

void lighter(const std::array<Source, 2>& inputs, const Target& dst) {
    for_each_pixel_chunk<2>(inputs, dst,
                            [](const std::array<const uint8_t*, 2>& chunks, uint8_t* output) {
                                saturating_add(u8x32::from_slice(chunks[0]),
                                               u8x32::from_slice(chunks[1]))
                                    .store_slice(output);
                            });
}

template<typename F>
void porter_duff(const std::array<Source, 2>& inputs, const Target& dst, F f) {
    for_each_pixel_chunk<2>(inputs, dst,
                            [&](const std::array<const uint8_t*, 2>& chunks, uint8_t* output) {
                                combine(Wide::load(chunks[0]), Wide::load(chunks[1]), f)
                                    .store(output);
                            });
}

} // namespace

void composite(const Source& src, const Source& backdrop, const Target& dst,
               filtra_types::CompositeOperator operator_) {
    const std::array<Source, 2> inputs{src, backdrop};

    using Kind = filtra_types::CompositeOperator::Kind;

    switch (operator_.kind) {
        case Kind::Lighter:
            lighter(inputs, dst);
            return;
        case Kind::Arithmetic:
            arithmetic(inputs, dst, {operator_.k1, operator_.k2, operator_.k3, operator_.k4});
            return;
        default:
            break;
    }

    porter_duff(inputs, dst, [&](const u16x16& cs, const u16x16& sa, const u16x16& cb,
                                 const u16x16& ba) -> u16x16 {
        switch (operator_.kind) {
            case Kind::In:
                return div255(cs * ba);
            case Kind::Out:
                return div255(cs * (C255 - ba));
            case Kind::Atop:
                return div255(cs * ba + cb * (C255 - sa));
            case Kind::Xor:
                return div255(cs * (C255 - ba) + cb * (C255 - sa));
            default:
                return source_over(cs, sa, cb, ba);
        }
    });
}

} // namespace filtra_kernels
