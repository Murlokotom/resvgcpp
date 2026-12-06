#include "color.hpp"

#include <cmath>

namespace tiny_skia {

static std::array<uint8_t, 4> color_f32_to_u8(NormalizedF32 r, NormalizedF32 g, NormalizedF32 b, NormalizedF32 a) {
    return {
        static_cast<uint8_t>(r.get() * 255.0f + 0.5f),
        static_cast<uint8_t>(g.get() * 255.0f + 0.5f),
        static_cast<uint8_t>(b.get() * 255.0f + 0.5f),
        static_cast<uint8_t>(a.get() * 255.0f + 0.5f),
    };
}

PremultipliedColorU8 ColorU8::premultiply() const {
    uint8_t a_ = alpha();
    if (a_ != ALPHA_U8_OPAQUE) {
        return PremultipliedColorU8::from_rgba_unchecked(
            premultiply_u8(red(), a_),
            premultiply_u8(green(), a_),
            premultiply_u8(blue(), a_),
            a_
        );
    } else {
        return PremultipliedColorU8::from_rgba_unchecked(red(), green(), blue(), a_);
    }
}

const PremultipliedColorU8 PremultipliedColorU8::TRANSPARENT = PremultipliedColorU8::from_rgba_unchecked(0, 0, 0, 0);

ColorU8 PremultipliedColorU8::demultiply() const {
    AlphaU8 alpha_ = alpha();
    if (alpha_ == ALPHA_U8_OPAQUE) {
        return ColorU8{r, g, b, a};
    } else {
        double ad = static_cast<double>(alpha_) / 255.0;
        return ColorU8::from_rgba(
            static_cast<uint8_t>(static_cast<double>(red()) / ad + 0.5),
            static_cast<uint8_t>(static_cast<double>(green()) / ad + 0.5),
            static_cast<uint8_t>(static_cast<double>(blue()) / ad + 0.5),
            alpha_
        );
    }
}

const Color Color::TRANSPARENT = Color{NormalizedF32::ZERO, NormalizedF32::ZERO, NormalizedF32::ZERO, NormalizedF32::ZERO};
const Color Color::BLACK = Color{NormalizedF32::ZERO, NormalizedF32::ZERO, NormalizedF32::ZERO, NormalizedF32::ONE};
const Color Color::WHITE = Color{NormalizedF32::ONE, NormalizedF32::ONE, NormalizedF32::ONE, NormalizedF32::ONE};

void Color::apply_opacity(float opacity) {
    float o = bound(0.0f, opacity, 1.0f);
    a = NormalizedF32::new_clamped(a.get() * o);
}

PremultipliedColor Color::premultiply() const {
    if (is_opaque()) {
        return PremultipliedColor{r, g, b, a};
    } else {
        return PremultipliedColor{
            NormalizedF32::new_clamped(r.get() * a.get()),
            NormalizedF32::new_clamped(g.get() * a.get()),
            NormalizedF32::new_clamped(b.get() * a.get()),
            a,
        };
    }
}

ColorU8 Color::to_color_u8() const {
    auto c = color_f32_to_u8(r, g, b, a);
    return ColorU8::from_rgba(c[0], c[1], c[2], c[3]);
}

Color PremultipliedColor::demultiply() const {
    float a_ = a.get();
    if (a_ == 0.0f) {
        return Color::TRANSPARENT;
    } else {
        return Color{
            NormalizedF32::new_clamped(r.get() / a_),
            NormalizedF32::new_clamped(g.get() / a_),
            NormalizedF32::new_clamped(b.get() / a_),
            a,
        };
    }
}

PremultipliedColorU8 PremultipliedColor::to_color_u8() const {
    auto c = color_f32_to_u8(r, g, b, a);
    return PremultipliedColorU8::from_rgba_unchecked(c[0], c[1], c[2], c[3]);
}

uint8_t premultiply_u8(uint8_t c, uint8_t a) {
    uint32_t prod = static_cast<uint32_t>(c) * static_cast<uint32_t>(a) + 128;
    return static_cast<uint8_t>((prod + (prod >> 8)) >> 8);
}

NormalizedF32 ColorSpace_expand_channel(ColorSpace cs, NormalizedF32 x) {
    switch (cs) {
        case ColorSpace::Linear:
            return x;
        case ColorSpace::Gamma2:
            return NormalizedF32::new_clamped(x.get() * x.get());
        case ColorSpace::SimpleSRGB:
            return NormalizedF32::new_clamped(approx_powf(x.get(), 2.2f));
        case ColorSpace::FullSRGBGamma: {
            float xv = x.get();
            if (xv <= 0.04045f) {
                xv = xv / 12.92f;
            } else {
                xv = approx_powf((xv + 0.055f) / 1.055f, 2.4f);
            }
            return NormalizedF32::new_clamped(xv);
        }
    }
    return x;
}

Color ColorSpace_expand_color(ColorSpace cs, Color color) {
    color.r = ColorSpace_expand_channel(cs, color.r);
    color.g = ColorSpace_expand_channel(cs, color.g);
    color.b = ColorSpace_expand_channel(cs, color.b);
    return color;
}

NormalizedF32 ColorSpace_compress_channel(ColorSpace cs, NormalizedF32 x) {
    switch (cs) {
        case ColorSpace::Linear:
            return x;
        case ColorSpace::Gamma2:
            return NormalizedF32::new_clamped(std::sqrt(x.get()));
        case ColorSpace::SimpleSRGB:
            return NormalizedF32::new_clamped(approx_powf(x.get(), 0.45454545f));
        case ColorSpace::FullSRGBGamma: {
            float xv = x.get();
            if (xv <= 0.0031308f) {
                xv = xv * 12.92f;
            } else {
                xv = approx_powf(xv, 0.416666666f) * 1.055f - 0.055f;
            }
            return NormalizedF32::new_clamped(xv);
        }
    }
    return x;
}

std::optional<pipeline::Stage> ColorSpace_expand_stage(ColorSpace cs) {
    switch (cs) {
        case ColorSpace::Linear: return std::nullopt;
        case ColorSpace::Gamma2: return pipeline::Stage::GammaExpand2;
        case ColorSpace::SimpleSRGB: return pipeline::Stage::GammaExpand22;
        case ColorSpace::FullSRGBGamma: return pipeline::Stage::GammaExpandSrgb;
    }
    return std::nullopt;
}

std::optional<pipeline::Stage> ColorSpace_expand_dest_stage(ColorSpace cs) {
    switch (cs) {
        case ColorSpace::Linear: return std::nullopt;
        case ColorSpace::Gamma2: return pipeline::Stage::GammaExpandDestination2;
        case ColorSpace::SimpleSRGB: return pipeline::Stage::GammaExpandDestination22;
        case ColorSpace::FullSRGBGamma: return pipeline::Stage::GammaExpandDestinationSrgb;
    }
    return std::nullopt;
}

std::optional<pipeline::Stage> ColorSpace_compress_stage(ColorSpace cs) {
    switch (cs) {
        case ColorSpace::Linear: return std::nullopt;
        case ColorSpace::Gamma2: return pipeline::Stage::GammaCompress2;
        case ColorSpace::SimpleSRGB: return pipeline::Stage::GammaCompress22;
        case ColorSpace::FullSRGBGamma: return pipeline::Stage::GammaCompressSrgb;
    }
    return std::nullopt;
}

} // namespace tiny_skia

