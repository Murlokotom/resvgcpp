// Port of filtra_kernels/src/arithmetic.hpp.

#pragma once

#include "pixmap.hpp"

#include <array>

namespace filtra_kernels {

/// The `arithmetic` operator of `feComposite`.
void arithmetic(const std::array<Source, 2>& inputs, const Target& dst,
                const std::array<float, 4>& k);

} // namespace filtra_kernels