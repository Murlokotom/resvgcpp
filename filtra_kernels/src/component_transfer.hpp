// Port of filtra_kernels/src/component_transfer.hpp.

#pragma once

#include "pixmap.hpp"

#include <array>
#include <span>

namespace filtra_kernels {

/// `feComponentTransfer`, with every function given as piecewise linear segments.
void component_transfer(const Source& src, const Target& dst,
                        const std::array<std::span<const std::array<float, 2>>, 4>& functions);

} // namespace filtra_kernels