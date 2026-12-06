// Port of imagesize-0.15.0/src/container/dds.rs

#include "container/dds.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::container::dds {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(12)) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Little);
    if (!height) return std::nullopt;
    auto width = util::read_u32(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 4 && std::memcmp(header.data(), "DDS ", 4) == 0;
}

std::optional<DdsCompression> detect_compression(Reader& reader) {
    // DDS header structure:
    // Signature: "DDS " (4 bytes)
    // Header size: 124 (4 bytes)
    // Flags: various flags (4 bytes)
    // Height, Width: (4 bytes each)
    // PitchOrLinearSize: (4 bytes)
    // Depth: (4 bytes)
    // MipMapCount: (4 bytes)
    // Reserved1: (44 bytes)
    // Pixel Format: (32 bytes)
    //   - Size: 32 (4 bytes)
    //   - Flags: (4 bytes)
    //   - FourCC: (4 bytes) - this tells us the compression format
    //   - RGBBitCount: (4 bytes)
    //   - RBitMask, GBitMask, BBitMask, ABitMask: (16 bytes)

    if (!reader.seek_start(84)) return std::nullopt; // Skip to pixel format FourCC
    uint8_t fourcc[4];
    if (!reader.read_exact(fourcc, 4)) return std::nullopt;

    auto eq = [&](const char* s) { return std::memcmp(fourcc, s, 4) == 0; };

    if (eq("DXT1")) return DdsCompression::Bc1;
    if (eq("DXT3")) return DdsCompression::Bc2;
    if (eq("DXT5")) return DdsCompression::Bc3;
    if (eq("ATI1") || eq("BC4U") || eq("BC4S")) return DdsCompression::Bc4;
    if (eq("ATI2") || eq("BC5U") || eq("BC5S")) return DdsCompression::Bc5;
    if (eq("BC6H")) return DdsCompression::Bc6h;
    if (eq("BC7U") || eq("BC7L")) return DdsCompression::Bc7;
    if (eq("DX10")) {
        // DX10 extended header starts right after the main DDS header (128
        // bytes from start). Skip the rest of the pixel format, caps, and
        // reserved2 fields first.
        if (!reader.seek_start(128)) return std::nullopt; // Jump to DX10 extended header
        auto dxgi_format = util::read_u32(reader, util::Endian::Little);
        if (!dxgi_format) return std::nullopt;
        switch (*dxgi_format) {
            case 95: return DdsCompression::Bc6h; // DXGI_FORMAT_BC6H_UF16
            case 96: return DdsCompression::Bc6h; // DXGI_FORMAT_BC6H_SF16
            case 98: return DdsCompression::Bc7;  // DXGI_FORMAT_BC7_UNORM
            case 99: return DdsCompression::Bc7;  // DXGI_FORMAT_BC7_UNORM_SRGB
            default: return DdsCompression::Unknown;
        }
    }
    if (fourcc[0] == 0 && fourcc[1] == 0 && fourcc[2] == 0 && fourcc[3] == 0) {
        // No FourCC, check if it's uncompressed.
        // We need to check the RGB bit count and masks.
        auto rgb_bit_count = util::read_u32(reader, util::Endian::Little);
        if (!rgb_bit_count) return std::nullopt;
        switch (*rgb_bit_count) {
            case 32: return DdsCompression::Rgba32;
            case 24: return DdsCompression::Rgb24;
            default: return DdsCompression::Unknown;
        }
    }
    return DdsCompression::Unknown;
}

} // namespace imagesize::container::dds
