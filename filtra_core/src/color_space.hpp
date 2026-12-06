// Port of filtra_core/src/color_space.hpp.

#pragma once

namespace filtra_core {

/// The color space of an image.
enum class ColorSpace {
    /// Gamma-encoded sRGB.
    Srgb,
    /// Linear-light sRGB.
    LinearRgb,
};

} // namespace filtra_core
