// Port of filtra_kernels/src/composite.hpp.

#pragma once

#include "pixmap.hpp"

#include "../../filtra_types/src/primitive/mod.hpp"

#include <array>
#include <cstdint>

namespace filtra_kernels {

/// `feComposite`.
void composite(const Source& src, const Source& backdrop, const Target& dst,
               filtra_types::CompositeOperator operator_);

} // namespace filtra_kernels