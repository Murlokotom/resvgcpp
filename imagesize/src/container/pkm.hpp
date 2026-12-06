// Port of imagesize-0.15.0/src/container/pkm.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::container::pkm {

/// Compression formats for PKM containers (ETC/EAC family).
enum class PkmCompression {
    Etc1,
    Etc2,
    Etc2A1,
    Etc2A8,
    EacR,
    EacRg,
    EacRSigned,
    EacRgSigned,
    Unknown,
};

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header);
bool matches_eac(std::span<const uint8_t> header);
std::optional<PkmCompression> detect_compression(Reader& reader);

} // namespace imagesize::container::pkm
