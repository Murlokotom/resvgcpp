// Port of filtra_kernels/src/morphology.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_types/src/primitive/mod.hpp"

#include <array>

namespace filtra_kernels {

/// `feMorphology`, with the radii in pixels.
void morphology(const Source& src, const Target& dst, filtra_types::MorphologyOperator operator_,
                const std::array<uint32_t, 2>& radius);

} // namespace filtra_kernels