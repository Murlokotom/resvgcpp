// Port of imagesize-0.15.0/src/container/atc.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::container::atc {

/// Compression formats for ATC containers.
enum class AtcCompression {
    Rgb,
    RgbaExplicit,
    RgbaInterpolated,
    Unknown,
};

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header);
std::optional<AtcCompression> detect_compression(Reader& reader);

} // namespace imagesize::container::atc
