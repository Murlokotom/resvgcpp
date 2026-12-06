// Port of filtra_kernels/src/flood.hpp.

#pragma once

#include "pixmap.hpp"

#include <array>
#include <cstdint>

namespace filtra_kernels {

/// `feFlood`.
void flood(const Target& dst, const std::array<uint8_t, 4>& color);

} // namespace filtra_kernels