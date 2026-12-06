// Port of filtra_kernels/src/convolve_matrix.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_core/src/convolve_matrix.hpp"

namespace filtra_kernels {

/// `feConvolveMatrix`, in pixels.
void convolve_matrix(const Source& src, const Target& dst, const filtra_core::Convolution& convolution);

} // namespace filtra_kernels