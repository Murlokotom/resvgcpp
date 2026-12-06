// Port of imagesize-0.15.0/src/container/dds.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::container::dds {

/// Compression formats for DDS containers.
enum class DdsCompression {
    Bc1,
    Bc2,
    Bc3,
    Bc4,
    Bc5,
    Bc6h,
    Bc7,
    Rgba32,
    Rgb24,
    Unknown,
};

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header);
std::optional<DdsCompression> detect_compression(Reader& reader);

} // namespace imagesize::container::dds
