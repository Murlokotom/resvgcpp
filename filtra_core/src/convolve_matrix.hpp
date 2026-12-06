// Port of filtra_core/src/convolve_matrix.rs

#pragma once

#include "../../filtra_types/src/primitive/mod.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace filtra_core {

/// A convolution with a matrix of weights (`feConvolveMatrix`).
struct Convolution {
    /// The number of columns and rows of `weights`.
    std::array<uint32_t, 2> size{};
    /// The weights in row-major order, each multiplying the pixel it covers.
    std::vector<float> weights;
    /// The column and row of the weight that covers the pixel being computed.
    std::array<uint32_t, 2> target{};
    /// The value added to alpha, and times alpha to each color.
    float bias = 0.0f;
    /// How the input is extended beyond the edges of the target.
    filtra_types::EdgeMode edge_mode = filtra_types::EdgeMode::None;
    /// Whether only the unpremultiplied colors are convolved, keeping alpha.
    bool preserve_alpha = false;

    bool operator==(const Convolution&) const = default;
};

} // namespace filtra_core
