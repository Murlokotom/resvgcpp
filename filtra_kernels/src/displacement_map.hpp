// Port of filtra_kernels/src/displacement_map.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_types/src/primitive/mod.hpp"

#include <array>

namespace filtra_kernels {

/// `feDisplacementMap`, with `scale` in pixels.
void displacement_map(const Source& src, const Source& map, const Target& dst,
                      const std::array<float, 2>& scale,
                      const std::array<filtra_types::ColorChannel, 2>& channels);

} // namespace filtra_kernels