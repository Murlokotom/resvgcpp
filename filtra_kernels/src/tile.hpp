// Port of filtra_kernels/src/tile.hpp.

#pragma once

#include "pixmap.hpp"

namespace filtra_kernels {

/// `feTile`.
void tile(const Source& src, const Target& dst, const IntRect& cell);

} // namespace filtra_kernels