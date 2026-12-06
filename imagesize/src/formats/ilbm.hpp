// Port of imagesize-0.15.0/src/formats/ilbm.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::formats::ilbm {

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header);

} // namespace imagesize::formats::ilbm
