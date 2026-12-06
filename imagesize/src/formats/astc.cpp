// Port of imagesize-0.15.0/src/formats/astc.rs

#include "formats/astc.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::formats::astc {

std::optional<ImageSize> size(Reader& reader) {
    // Skip magic + block dimensions
    if (!reader.seek_start(7)) return std::nullopt;

    // Read 3-byte little-endian values for image dimensions
    uint8_t xsize_bytes[4] = {0, 0, 0, 0};
    if (!reader.read_exact(xsize_bytes, 3)) return std::nullopt;
    size_t width = static_cast<size_t>(xsize_bytes[0]) |
                   (static_cast<size_t>(xsize_bytes[1]) << 8) |
                   (static_cast<size_t>(xsize_bytes[2]) << 16);

    uint8_t ysize_bytes[4] = {0, 0, 0, 0};
    if (!reader.read_exact(ysize_bytes, 3)) return std::nullopt;
    size_t height = static_cast<size_t>(ysize_bytes[0]) |
                    (static_cast<size_t>(ysize_bytes[1]) << 8) |
                    (static_cast<size_t>(ysize_bytes[2]) << 16);

    return ImageSize{width, height};
}

bool matches(std::span<const uint8_t> header) {
    // ASTC magic number is 0x13 0xAB 0xA? 0x5C (third byte can be A0 or A1)
    return header.size() >= 4 && header[0] == 0x13 && header[1] == 0xAB &&
           (header[2] == 0xA0 || header[2] == 0xA1) && header[3] == 0x5C;
}

} // namespace imagesize::formats::astc
