// Port of tiny-skia/src/color.rs

#pragma once

#include <cstdint>
#include <optional>
#include <array>

#include "floating_point.hpp"
#include "math.hpp"
#include "pipeline/stage.hpp"

namespace tiny_skia {

using tiny_skia_path::NormalizedF32;
using AlphaU8 = uint8_t;
inline constexpr AlphaU8 ALPHA_U8_TRANSPARENT = 0x00;
inline constexpr AlphaU8 ALPHA_U8_OPAQUE = 0xFF;

inline const NormalizedF32 ALPHA_TRANSPARENT = NormalizedF32::ZERO;
inline const NormalizedF32 ALPHA_OPAQUE = NormalizedF32::ONE;

struct PremultipliedColorU8;
struct PremultipliedColor;

struct ColorU8 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;

    static constexpr ColorU8 from_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        return ColorU8{r, g, b, a};
    }

    uint8_t red() const { return r; }
    uint8_t green() const { return g; }
    uint8_t blue() const { return b; }
    uint8_t alpha() const { return a; }

    bool is_opaque() const { return a == ALPHA_U8_OPAQUE; }
    PremultipliedColorU8 premultiply() const;
    bool operator==(const ColorU8&) const = default;
};

struct PremultipliedColorU8 {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;

    static const PremultipliedColorU8 TRANSPARENT;

    static std::optional<PremultipliedColorU8> from_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        if (r <= a && g <= a && b <= a) return PremultipliedColorU8{r, g, b, a};
        return std::nullopt;
    }

    static constexpr PremultipliedColorU8 from_rgba_unchecked(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        return PremultipliedColorU8{r, g, b, a};
    }

    uint8_t red() const { return r; }
    uint8_t green() const { return g; }
    uint8_t blue() const { return b; }
    uint8_t alpha() const { return a; }

    bool is_opaque() const { return a == ALPHA_U8_OPAQUE; }
    ColorU8 demultiply() const;
    bool operator==(const PremultipliedColorU8&) const = default;
};

struct Color {
    NormalizedF32 r = NormalizedF32::ZERO;
    NormalizedF32 g = NormalizedF32::ZERO;
    NormalizedF32 b = NormalizedF32::ZERO;
    NormalizedF32 a = NormalizedF32::ZERO;

    static const Color TRANSPARENT;
    static const Color BLACK;
    static const Color WHITE;

    static Color from_rgba_unchecked(float r, float g, float b, float a) {
        return Color{NormalizedF32::new_unchecked(r), NormalizedF32::new_unchecked(g), NormalizedF32::new_unchecked(b), NormalizedF32::new_unchecked(a)};
    }

    static std::optional<Color> from_rgba(float r, float g, float b, float a) {
        auto rn = NormalizedF32::new_(r);
        auto gn = NormalizedF32::new_(g);
        auto bn = NormalizedF32::new_(b);
        auto an = NormalizedF32::new_(a);
        if (!rn || !gn || !bn || !an) return std::nullopt;
        return Color{*rn, *gn, *bn, *an};
    }

    static Color from_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        return Color{NormalizedF32::new_u8(r), NormalizedF32::new_u8(g), NormalizedF32::new_u8(b), NormalizedF32::new_u8(a)};
    }

    float red() const { return r.get(); }
    float green() const { return g.get(); }
    float blue() const { return b.get(); }
    float alpha() const { return a.get(); }

    void set_red(float c) { r = NormalizedF32::new_clamped(c); }
    void set_green(float c) { g = NormalizedF32::new_clamped(c); }
    void set_blue(float c) { b = NormalizedF32::new_clamped(c); }
    void set_alpha(float c) { a = NormalizedF32::new_clamped(c); }

    void apply_opacity(float opacity);
    bool is_opaque() const { return a == ALPHA_OPAQUE; }

    PremultipliedColor premultiply() const;
    ColorU8 to_color_u8() const;

    bool operator==(const Color&) const = default;
};

struct PremultipliedColor {
    NormalizedF32 r = NormalizedF32::ZERO;
    NormalizedF32 g = NormalizedF32::ZERO;
    NormalizedF32 b = NormalizedF32::ZERO;
    NormalizedF32 a = NormalizedF32::ZERO;

    float red() const { return r.get(); }
    float green() const { return g.get(); }
    float blue() const { return b.get(); }
    float alpha() const { return a.get(); }

    Color demultiply() const;
    PremultipliedColorU8 to_color_u8() const;

    bool operator==(const PremultipliedColor&) const = default;
};

uint8_t premultiply_u8(uint8_t c, uint8_t a);

enum class ColorSpace {
    Linear,
    Gamma2,
    SimpleSRGB,
    FullSRGBGamma,
};

inline ColorSpace ColorSpace_default() { return ColorSpace::Linear; }

NormalizedF32 ColorSpace_expand_channel(ColorSpace cs, NormalizedF32 x);
Color ColorSpace_expand_color(ColorSpace cs, Color color);
NormalizedF32 ColorSpace_compress_channel(ColorSpace cs, NormalizedF32 x);
std::optional<pipeline::Stage> ColorSpace_expand_stage(ColorSpace cs);
std::optional<pipeline::Stage> ColorSpace_expand_dest_stage(ColorSpace cs);
std::optional<pipeline::Stage> ColorSpace_compress_stage(ColorSpace cs);

} // namespace tiny_skia
