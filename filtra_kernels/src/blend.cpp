// Port of filtra_kernels/src/blend.rs

#include "blend.hpp"

#include "simd.hpp"

#include <algorithm>
#include <functional>

namespace filtra_kernels {

namespace {

using filtra_types::BlendMode;

u16x16 mixed_hard_light(const u16x16& cs, const u16x16& sa, const u16x16& cb, const u16x16& ba) {
    const u16x16 multiply = (cs * cb) << 1;
    const u16x16 screen = sa * ba - (((ba - cb) * (sa - cs)) << 1);

    return select(le(cs << 1, sa), multiply, screen);
}

u16x16 integer_mixed(BlendMode mode, const u16x16& cs, const u16x16& sa, const u16x16& cb,
                     const u16x16& ba) {
    switch (mode) {
        case BlendMode::Multiply:
            return cs * cb;
        case BlendMode::Screen:
            return cs * ba + cb * sa - cs * cb;
        case BlendMode::Overlay:
            return mixed_hard_light(cb, ba, cs, sa);
        case BlendMode::Darken:
            return min(cs * ba, cb * sa);
        case BlendMode::Lighten:
            return max(cs * ba, cb * sa);
        case BlendMode::HardLight:
            return mixed_hard_light(cs, sa, cb, ba);
        case BlendMode::Difference: {
            const u16x16 s = cs * ba;
            const u16x16 b = cb * sa;
            return max(s, b) - min(s, b);
        }
        case BlendMode::Exclusion:
            return cs * ba + cb * sa - ((cs * cb) << 1);
        default:
            return cs * ba;
    }
}

f32x8 dodge(const f32x8& cs, const f32x8& sa, const f32x8& cb, const f32x8& ba) {
    const f32x8 both = sa * ba;
    const f32x8 quotient = (cb * sa * sa / (sa - cs));
    const f32x8 mixed = select(ge(cs, sa), both, min(quotient, both));

    return select(le(cb, f32x8::splat(0.0f)), f32x8::splat(0.0f), mixed);
}

f32x8 burn(const f32x8& cs, const f32x8& sa, const f32x8& cb, const f32x8& ba) {
    const f32x8 both = sa * ba;
    const f32x8 mixed = both - min(((ba - cb) * sa * sa / cs), both);
    const f32x8 zeroed = select(le(cs, f32x8::splat(0.0f)), f32x8::splat(0.0f), mixed);

    return select(ge(cb, ba), both, zeroed);
}

f32x8 soft(const f32x8& s, const f32x8& b) {
    const f32x8 d = select(le(b, f32x8::splat(0.25f)),
                           mul_add(mul_add(b, f32x8::splat(16.0f), f32x8::splat(-12.0f)), b,
                                   f32x8::splat(4.0f)) * b,
                           sqrt(b));
    const f32x8 darken = b - (f32x8::splat(1.0f) - s * f32x8::splat(2.0f)) * b *
                                 (f32x8::splat(1.0f) - b);
    const f32x8 lighten = mul_add(s * f32x8::splat(2.0f) - f32x8::splat(1.0f), d - b, b);

    return select(le(s, f32x8::splat(0.5f)), darken, lighten);
}

f32x8 lum(const std::array<f32x8, 3>& color) {
    const auto [r, g, b] = color;
    return mul_add(r, f32x8::splat(0.3f),
                   mul_add(g, f32x8::splat(0.59f), b * f32x8::splat(0.11f)));
}

f32x8 sat(const std::array<f32x8, 3>& color) {
    const auto [r, g, b] = color;
    return max(max(r, g), b) - min(min(r, g), b);
}

std::array<f32x8, 3> set_lum(const std::array<f32x8, 3>& color, const f32x8& l,
                             const f32x8& bound) {
    const f32x8 d = l - lum(color);
    const f32x8 r = color[0] + d;
    const f32x8 g = color[1] + d;
    const f32x8 b = color[2] + d;
    const f32x8 n = min(min(r, g), b);
    const f32x8 x = max(max(r, g), b);
    // Both steps of `ClipColor` scale the color around `l` by a factor that is the same for every
    // component, so they combine into one scale per pixel.
    const f32x8 one = f32x8::splat(1.0f);
    const f32x8 scale = select(lt(n, f32x8::splat(0.0f)), l / (l - n), one) *
                        select(gt(x, bound), (bound - l) / (x - l), one);

    return {mul_add(r - l, scale, l), mul_add(g - l, scale, l), mul_add(b - l, scale, l)};
}

std::array<f32x8, 3> set_sat(const std::array<f32x8, 3>& color, const f32x8& s) {
    const auto [r, g, b] = color;
    const f32x8 n = min(min(r, g), b);
    const f32x8 x = max(max(r, g), b);
    // Moving the minimum to 0 and scaling by `s / (max - min)` sets the maximum to `s` and the
    // middle component as `SetSat` does, without sorting the components.
    const f32x8 scale = s / (x - n);
    const auto saturated = gt(x, n);
    const f32x8 zero = f32x8::splat(0.0f);

    return {select(saturated, (r - n) * scale, zero), select(saturated, (g - n) * scale, zero),
            select(saturated, (b - n) * scale, zero)};
}

std::array<f32x8, 3> float_mixed(BlendMode mode, const std::array<f32x8, 4>& s,
                                 const std::array<f32x8, 4>& b) {
    switch (mode) {
        case BlendMode::ColorDodge:
            return {dodge(s[0], s[3], b[0], b[3]), dodge(s[1], s[3], b[1], b[3]),
                    dodge(s[2], s[3], b[2], b[3])};
        case BlendMode::ColorBurn:
            return {burn(s[0], s[3], b[0], b[3]), burn(s[1], s[3], b[1], b[3]),
                    burn(s[2], s[3], b[2], b[3])};
        case BlendMode::SoftLight: {
            const f32x8 both = s[3] * b[3];
            const auto us = unpremultiply(s);
            const auto ub = unpremultiply(b);

            return {soft(us[0], ub[0]) * both, soft(us[1], ub[1]) * both, soft(us[2], ub[2]) * both};
        }
        case BlendMode::Hue:
        case BlendMode::Saturation:
        case BlendMode::Color: {
            const std::array<f32x8, 3> ss{s[0] * b[3], s[1] * b[3], s[2] * b[3]};
            const std::array<f32x8, 3> bb{b[0] * s[3], b[1] * s[3], b[2] * s[3]};
            const f32x8 bound = s[3] * b[3];

            if (mode == BlendMode::Hue) {
                return set_lum(set_sat(ss, sat(bb)), lum(bb), bound);
            }
            if (mode == BlendMode::Saturation) {
                return set_lum(set_sat(bb, sat(ss)), lum(bb), bound);
            }
            return set_lum(ss, lum(bb), bound);
        }
        default: {
            const std::array<f32x8, 3> ss{s[0] * b[3], s[1] * b[3], s[2] * b[3]};
            const std::array<f32x8, 3> bb{b[0] * s[3], b[1] * s[3], b[2] * s[3]};
            const f32x8 bound = s[3] * b[3];

            return set_lum(bb, lum(ss), bound);
        }
    }
}

void integer(const std::array<Source, 2>& inputs, bool composite_, const Target& dst,
             const std::function<u16x16(u16x16, u16x16, u16x16, u16x16)>& mixed) {
    const u16x16 backdrop = u16x16::splat(composite_ ? 0xffff : 0);
    const u16x16 alpha = bitcast<u16x16>(u32x8::splat(0xffff0000u));

    const auto blended = [&](const u16x16& cs, const u16x16& sa, const u16x16& cb,
                             const u16x16& ba, const u16x16& mixed_value) {
        // The result is at most 255 * 255, so wrapping arithmetic gives it exactly even where a
        // term overflows.
        return div255(cs * (u16x16::splat(255) - ba) + mixed_value +
                      ((cb * (u16x16::splat(255) - sa)) & backdrop));
    };

    for_each_pixel_chunk<2>(inputs, dst,
                            [&](const std::array<const uint8_t*, 2>& chunks, uint8_t* output) {
                                const Wide s = Wide::load(chunks[0]);
                                const Wide b = Wide::load(chunks[1]);
                                const u16x16 sa = s.alpha();
                                const u16x16 ba = b.alpha();
                                // With `sa * ba` as its mixed value, the alpha channel follows the
                                // same formula as the colors.
                                const u16x16 odd = (mixed(s.odd, sa, b.odd, ba) & ~alpha) |
                                                   ((sa * ba) & alpha);

                                Wide{
                                    blended(s.even, sa, b.even, ba, mixed(s.even, sa, b.even, ba)),
                                    blended(s.odd, sa, b.odd, ba, odd),
                                }
                                    .store(output);
                            });
}

void float_(const std::array<Source, 2>& inputs, bool composite_, const Target& dst,
            const std::function<std::array<f32x8, 3>(const std::array<f32x8, 4>&,
                                                   const std::array<f32x8, 4>&)>& mixed) {
    const float backdrop_factor = composite_ ? 1.0f : 0.0f;

    for_each_pixel_chunk<2>(inputs, dst,
                            [&](const std::array<const uint8_t*, 2>& chunks, uint8_t* output) {
                                const auto s = unpack(chunks[0]);
                                const auto b = unpack(chunks[1]);
                                const auto mixed_value = mixed(s, b);
                                const f32x8 both = s[3] * b[3];
                                const f32x8 source = f32x8::splat(255.0f) - b[3];
                                const f32x8 backdrop =
                                    (f32x8::splat(255.0f) - s[3]) * f32x8::splat(backdrop_factor);
                                const auto channel = [&](size_t i) {
                                    const f32x8 m = max(min(mixed_value[i], both),
                                                        f32x8::splat(0.0f));
                                    return mul_add(s[i], source, mul_add(b[i], backdrop, m)) *
                                           f32x8::splat(1.0f / 255.0f);
                                };

                                pack({channel(0), channel(1), channel(2),
                                      mul_add(b[3] * backdrop, f32x8::splat(1.0f / 255.0f), s[3])},
                                     output);
                            });
}

} // namespace

void blend(const Source& src, const Source& backdrop, const Target& dst, BlendMode mode,
           bool composite_) {
    const std::array<Source, 2> inputs{src, backdrop};

    switch (mode) {
        case BlendMode::ColorDodge:
        case BlendMode::ColorBurn:
        case BlendMode::SoftLight:
        case BlendMode::Hue:
        case BlendMode::Saturation:
        case BlendMode::Color:
        case BlendMode::Luminosity:
            float_(inputs, composite_, dst, [&](const auto& s, const auto& b) {
                return float_mixed(mode, s, b);
            });
            return;
        default:
            integer(inputs, composite_, dst, [&](const u16x16& cs, const u16x16& sa,
                                                 const u16x16& cb, const u16x16& ba) {
                return integer_mixed(mode, cs, sa, cb, ba);
            });
            return;
    }
}

} // namespace filtra_kernels
