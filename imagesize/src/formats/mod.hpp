// Port of imagesize-0.15.0/src/formats/mod.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::formats {

std::optional<ImageType> image_type(Reader& reader);

} // namespace imagesize::formats
