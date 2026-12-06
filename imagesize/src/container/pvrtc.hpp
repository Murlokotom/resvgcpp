// Port of imagesize-0.15.0/src/container/pvrtc.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::container::pvrtc {

/// Compression formats for PVRTC containers.
enum class PvrtcCompression {
    Pvrtc2BppRgb,
    Pvrtc2BppRgba,
    Pvrtc4BppRgb,
    Pvrtc4BppRgba,
    Etc2Rgb,
    Etc2Rgba,
    Etc2RgbA1,
    EacR11,
    EacRg11,
    Unknown,
};

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header);
std::optional<PvrtcCompression> detect_compression(Reader& reader);

} // namespace imagesize::container::pvrtc
