// Port of filtra_core/src/turbulence.rs

#pragma once

#include "rect.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace filtra_core {

/// Perlin turbulence (`feTurbulence`).
struct Turbulence {
    /// The base frequencies along the x- and y-axis, in cycles per pixel.
    std::array<float, 2> base_frequency{};
    /// The number of octaves.
    uint32_t octaves = 0;
    /// The seed of the random numbers.
    int64_t seed = 0;
    /// The pixels the noise tiles, if it is stitched.
    std::optional<IntRect> stitch_tile;
    /// Whether to sum the octaves (`fractalNoise`) instead of their absolute values.
    bool fractal_noise = false;
    /// The position of the noise's origin in pixels.
    std::array<float, 2> origin{};

    bool operator==(const Turbulence&) const = default;
};

} // namespace filtra_core
