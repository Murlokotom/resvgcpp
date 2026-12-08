// Port of harfrust-0.16.1/src/scale.rs
//
// Converts font units to the configured font scale, following HarfBuzz's
// rounding rules. With the default scale (what `usvg` uses) the multipliers are
// `1 << 16`, so `scale_x`/`scale_y` are the identity on ints and `scale_x_f`
// rounds to nearest with halves towards positive infinity.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace harfrust {

/// Port of `GlyphExtents`.
struct GlyphExtents {
    int32_t x_bearing = 0;
    int32_t y_bearing = 0;
    int32_t width = 0;
    int32_t height = 0;
};

/// Port of `Scale`.
class Scale {
public:
    /// Port of `Scale::default`.
    static constexpr Scale default_() { return Scale{}; }

    /// Port of `Scale::new`: identity when `scale` is absent or `upem` is zero.
    static Scale new_(bool has_scale, int32_t x_scale, int32_t y_scale, int32_t upem) {
        if (!has_scale || upem == 0) return Scale{};
        Scale s;
        s.x_mult_ = mult_from_scale(x_scale, upem);
        s.y_mult_ = mult_from_scale(y_scale, upem);
        const float upem_f = static_cast<float>(upem);
        s.x_multf_ = static_cast<float>(x_scale) / upem_f;
        s.y_multf_ = static_cast<float>(y_scale) / upem_f;
        return s;
    }

    /// Port of `scale_x`.
    [[nodiscard]] int32_t scale_x(int32_t x) const { return scale_by_mult(x, x_mult_); }
    /// Port of `scale_y`.
    [[nodiscard]] int32_t scale_y(int32_t y) const { return scale_by_mult(y, y_mult_); }

    /// Port of `scale_x_f`: round to nearest, halves towards +inf.
    [[nodiscard]] int32_t scale_x_f(float x) const { return round_(x * x_multf_); }
    /// Port of `scale_y_f`.
    [[nodiscard]] int32_t scale_y_f(float y) const { return round_(y * y_multf_); }

    /// Port of `scale_x_unrounded`.
    [[nodiscard]] float scale_x_unrounded(float x) const { return x * x_multf_; }
    /// Port of `scale_y_unrounded`.
    [[nodiscard]] float scale_y_unrounded(float y) const { return y * y_multf_; }

    /// Port of `clamp_x_advance`.
    [[nodiscard]] int32_t clamp_x_advance(int32_t advance) const {
        return clamp_advance(advance, x_multf_);
    }
    /// Port of `clamp_y_advance`.
    [[nodiscard]] int32_t clamp_y_advance(int32_t advance) const {
        return clamp_advance(advance, y_multf_);
    }

    /// Port of `scale_extents`.
    ///
    /// This is read-fonts' `Scale::scale_glyph_extents` (the same Rust source,
    /// reached through the trait impl in `scale.rs`): the corners are rounded
    /// outward so a box around fractional outlines stays tight.
    [[nodiscard]] GlyphExtents scale_extents(const GlyphExtents& extents) const {
        GlyphExtents out = extents;
        const float x1 = static_cast<float>(extents.x_bearing) * x_multf_;
        const float y1 = static_cast<float>(extents.y_bearing) * y_multf_;
        const float x2 =
            static_cast<float>(int64_t(extents.x_bearing) + int64_t(extents.width)) * x_multf_;
        const float y2 =
            static_cast<float>(int64_t(extents.y_bearing) + int64_t(extents.height)) * y_multf_;

        const auto [rx1, ry1, rx2, ry2] = round_outward(x1, y1, x2, y2);
        out.x_bearing = static_cast<int32_t>(rx1);
        out.y_bearing = static_cast<int32_t>(ry1);
        out.width = static_cast<int32_t>(double(rx2) - double(out.x_bearing));
        out.height = static_cast<int32_t>(double(ry2) - double(out.y_bearing));
        return out;
    }

    /// Port of `round`: HarfBuzz's `_hb_roundf`, which promotes to double
    /// before adding 0.5, so values just below a half round correctly.
    [[nodiscard]] static int32_t round_(float value) {
        return static_cast<int32_t>(std::floor(double(value) + 0.5));
    }

private:
    /// Port of `round_outward`.
    struct Outward {
        float x1, y1, x2, y2;
    };

    static Outward round_outward(float x1, float y1, float x2, float y2) {
        const bool x_forward = x1 <= x2;
        const bool y_forward = y1 >= y2;
        return Outward{
            x_forward ? std::floor(x1) : std::ceil(x1),
            y_forward ? std::ceil(y1) : std::floor(y1),
            x_forward ? std::ceil(x2) : std::floor(x2),
            y_forward ? std::floor(y2) : std::ceil(y2),
        };
    }

    /// Port of `mult_from_scale`.
    static int64_t mult_from_scale(int32_t scale, int32_t upem) {
        if (scale < 0) {
            return -((-int64_t(scale)) << 16) / int64_t(upem);
        }
        return (int64_t(scale) << 16) / int64_t(upem);
    }

    /// Port of `scale_by_mult`.
    static int32_t scale_by_mult(int32_t value, int64_t mult) {
        return static_cast<int32_t>((int64_t(value) * mult + 32768) >> 16);
    }

    static int32_t clamp_advance(int32_t advance, float scale) {
        if (scale < 0.0f) return std::min(advance, 0);
        return std::max(advance, 0);
    }

    int64_t x_mult_ = 1 << 16;
    int64_t y_mult_ = 1 << 16;
    float x_multf_ = 1.0f;
    float y_multf_ = 1.0f;
};

} // namespace harfrust
