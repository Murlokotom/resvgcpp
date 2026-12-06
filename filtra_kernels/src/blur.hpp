// Port of filtra_kernels/src/blur.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_core/src/blur.hpp"

#include <array>
#include <vector>

namespace filtra_kernels {

/// `feGaussianBlur` and `blur()`, with the standard deviations in pixels.
void gaussian_blur(const Source& src, const Target& dst, const std::array<float, 2>& std_dev);

} // namespace filtra_kernels