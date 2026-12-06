// Port of filtra_kernels/src/lighting.hpp.

#pragma once

#include "pixmap.hpp"
#include "../../filtra_core/src/lighting.hpp"

namespace filtra_kernels {

/// `feDiffuseLighting` and `feSpecularLighting`.
void lighting(const Source& src, const Target& dst, const filtra_core::Lighting& lighting);

} // namespace filtra_kernels