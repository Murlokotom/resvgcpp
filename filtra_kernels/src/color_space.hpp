// Port of filtra_kernels/src/color_space.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_core/src/color_space.hpp"

namespace filtra_kernels {

/// The conversion between the color spaces of `color-interpolation-filters`.
void convert(const Source& src, const Target& dst, filtra_core::ColorSpace from,
             filtra_core::ColorSpace to);

} // namespace filtra_kernels