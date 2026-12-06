// Port of imagesize-0.15.0/src/container/pvrtc.rs

#include "container/pvrtc.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::container::pvrtc {

std::optional<ImageSize> size(Reader& reader) {
    // Check if this is PVR v3 format or legacy format
    if (!reader.seek_start(0)) return std::nullopt;
    uint8_t magic[4];
    if (!reader.read_exact(magic, 4)) return std::nullopt;

    if (std::memcmp(magic, "PVR\x03", 4) == 0) {
        // PVR v3 format structure:
        // 0-3: Magic "PVR\x03"
        // 4-7: Flags
        // 8-15: Pixel format (8 bytes)
        // 16-19: Colour space
        // 20-23: Channel type
        // 24-27: Height
        // 28-31: Width
        // 32-35: Depth
        // ... rest of header
        if (!reader.seek_start(24)) return std::nullopt;
        auto height = util::read_u32(reader, util::Endian::Little);
        if (!height) return std::nullopt;
        auto width = util::read_u32(reader, util::Endian::Little);
        if (!width) return std::nullopt;
        return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
    }

    // Legacy PVR format structure:
    // Header size: 4 bytes (little-endian)
    // Height: 4 bytes (little-endian)
    // Width: 4 bytes (little-endian)
    // ... rest of legacy header
    if (!reader.seek_start(4)) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Little);
    if (!height) return std::nullopt;
    auto width = util::read_u32(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    // PVRTC files can have different magic numbers:
    // Legacy format starts with header length (usually 52 bytes = 0x34000000 in
    // little endian). Modern format has "PVR!" magic at different offsets.
    if (header.size() >= 4) {
        // Check for legacy format (header size = 52)
        uint32_t header_size = static_cast<uint32_t>(header[0]) |
                               (static_cast<uint32_t>(header[1]) << 8) |
                               (static_cast<uint32_t>(header[2]) << 16) |
                               (static_cast<uint32_t>(header[3]) << 24);
        if (header_size == 52) return true;
    }

    // Check for "PVR!" magic at various positions
    if (header.size() >= 48) {
        if (std::memcmp(header.data() + 44, "PVR!", 4) == 0) return true;
    }

    // Check for "PVR\x03" which is the modern PVRTC format
    if (header.size() >= 4 && std::memcmp(header.data(), "PVR\x03", 4) == 0) return true;

    return false;
}

std::optional<PvrtcCompression> detect_compression(Reader& reader) {
    // Check if this is PVR v3 format or legacy format
    if (!reader.seek_start(0)) return std::nullopt;
    uint8_t magic[4];
    if (!reader.read_exact(magic, 4)) return std::nullopt;

    if (std::memcmp(magic, "PVR\x03", 4) == 0) {
        // PVR v3 format - read pixel format from offset 8-15
        if (!reader.seek_start(8)) return std::nullopt;
        auto pixel_format = util::read_u64(reader, util::Endian::Little);
        if (!pixel_format) return std::nullopt;

        switch (*pixel_format) {
            case 0: return PvrtcCompression::Pvrtc2BppRgb;  // PVRTCI_2BPP_RGB
            case 1: return PvrtcCompression::Pvrtc2BppRgba; // PVRTCI_2BPP_RGBA
            case 2: return PvrtcCompression::Pvrtc4BppRgb;  // PVRTCI_4BPP_RGB
            case 3: return PvrtcCompression::Pvrtc4BppRgba; // PVRTCI_4BPP_RGBA
            case 22: return PvrtcCompression::Etc2Rgb;      // ETC2_RGB
            case 23: return PvrtcCompression::Etc2Rgba;     // ETC2_RGBA
            case 24: return PvrtcCompression::Etc2RgbA1;    // ETC2_RGB_A1
            case 25: return PvrtcCompression::EacR11;       // EAC_R11
            case 26: return PvrtcCompression::EacRg11;      // EAC_RG11
            default: return PvrtcCompression::Unknown;
        }
    }

    // Legacy format - try to determine compression from other header fields.
    // For legacy format, we don't have the same pixel format field, so we'll
    // need to infer from other data or default to Unknown.
    return PvrtcCompression::Unknown;
}

} // namespace imagesize::container::pvrtc
