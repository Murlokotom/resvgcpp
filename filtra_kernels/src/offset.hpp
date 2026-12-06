// Port of filtra_kernels/src/offset.hpp.

#pragma once

#include "pixmap.hpp"

#include <array>

namespace filtra_kernels {

/// `feOffset`, by whole pixels.
void offset(const Source& src, const Target& dst, const std::array<int64_t, 2>& offset);

} // namespace filtra_kernels