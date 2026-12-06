// Port of filtra_kernels/src/color_matrix.hpp.

#pragma once

#include "pixmap.hpp"

#include <array>

namespace filtra_kernels {

/// `feColorMatrix`, with every `type` given as its matrix.
void color_matrix(const Source& src, const Target& dst, const std::array<float, 20>& matrix);

} // namespace filtra_kernels