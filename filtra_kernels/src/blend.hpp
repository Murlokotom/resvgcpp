// Port of filtra_kernels/src/blend.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_types/src/primitive/mod.hpp"

#include <array>

namespace filtra_kernels {

/// `feBlend` and `mix-blend-mode`.
void blend(const Source& src, const Source& backdrop, const Target& dst,
           filtra_types::BlendMode mode, bool composite_);

} // namespace filtra_kernels