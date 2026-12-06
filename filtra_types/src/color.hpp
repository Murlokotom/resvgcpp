// Port of filtra_types/src/color.rs

#pragma once

#include <algorithm>

namespace filtra_types {

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    static constexpr Color new_(float r, float g, float b, float a) { return {r,g,b,a}; }
    static constexpr Color black() { return {0,0,0,1}; }
    static constexpr Color white() { return {1,1,1,1}; }
    static constexpr Color transparent() { return {0,0,0,0}; }

    Color with_opacity(float opacity) const {
        return {r, g, b, std::clamp(a, 0.0f, 1.0f) * std::clamp(opacity, 0.0f, 1.0f)};
    }

    bool operator==(const Color&) const = default;
};

enum class ColorInterpolation {
    Auto,
    Srgb,
    LinearRgb,
};

inline ColorInterpolation color_interpolation_default() { return ColorInterpolation::LinearRgb; }

inline const char* color_interpolation_keyword(ColorInterpolation ci) {
    switch (ci) {
        case ColorInterpolation::Auto: return "auto";
        case ColorInterpolation::Srgb: return "sRGB";
        case ColorInterpolation::LinearRgb: return "linearRGB";
    }
    return "linearRGB";
}

} // namespace filtra_types
