// Port of imagesize-0.15.0/src/formats/tga.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::formats::tga {

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header, Reader& reader);

} // namespace imagesize::formats::tga
