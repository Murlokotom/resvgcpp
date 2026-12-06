// Port of filtra_kernels/src/alpha.hpp.

#pragma once

#include "pixmap.hpp"

namespace filtra_kernels {

/// The `SourceAlpha` input.
void alpha(const Source& src, const Target& dst);

} // namespace filtra_kernels