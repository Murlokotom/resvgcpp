// Port of filtra_kernels/src/turbulence.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_core/src/turbulence.hpp"

namespace filtra_kernels {

/// `feTurbulence`, sampled at the corner of each pixel with the smallest noise coordinates.
void turbulence(const Target& dst, const filtra_core::Turbulence& turbulence);

} // namespace filtra_kernels