// Port of imagesize-0.15.0/src/container/heif.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::container::heif {

// REFS: https://github.com/strukturag/libheif/blob/f0c1a863cabbccb2d280515b7ecc73e6717702dc/libheif/heif.h#L600
enum class Compression {
    Av1,
    Hevc,
    Jpeg,
    Unknown,
};

std::optional<ImageSize> size(Reader& reader);
std::optional<Compression> matches(std::span<const uint8_t> header, Reader& reader);

} // namespace imagesize::container::heif
