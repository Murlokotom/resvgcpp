// Port of filtra_kernels/src/merge.hpp.

#pragma once

#include "pixmap.hpp"

#include <span>

namespace filtra_kernels {

/// `feMerge`.
void merge(std::span<const Source> inputs, const Target& dst);

} // namespace filtra_kernels