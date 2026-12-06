// Port of imagesize-0.15.0/src/container/atc.rs

#include "container/atc.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::container::atc {

std::optional<ImageSize> size(Reader& reader) {
    // ATC files typically use DDS container format
    // But also can be in PKM format or custom ATC format

    // Try DDS format first
    uint8_t header[4];
    if (!reader.read_exact(header, 4)) return std::nullopt;

    if (std::memcmp(header, "DDS ", 4) == 0) {
        // DDS format - seek to dimensions
        if (!reader.seek_start(12)) return std::nullopt;
        auto height = util::read_u32(reader, util::Endian::Little);
        if (!height) return std::nullopt;
        auto width = util::read_u32(reader, util::Endian::Little);
        if (!width) return std::nullopt;
        return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
    }

    // Try PKM format (used by some ATC implementations)
    if (!reader.seek_start(0)) return std::nullopt;
    uint8_t pkm_header[8];
    if (!reader.read_exact(pkm_header, 8)) return std::nullopt;

    if (std::memcmp(pkm_header, "PKM ", 4) == 0 &&
        ((pkm_header[4] == '1' && pkm_header[5] == '0') ||
         (pkm_header[4] == '2' && pkm_header[5] == '0'))) {
        // Check for ATC-specific data types
        uint16_t data_type = static_cast<uint16_t>((pkm_header[6] << 8) | pkm_header[7]);
        if (data_type == 0x8C92 || data_type == 0x8C93 || data_type == 0x87EE) {
            // ATC_RGB, ATC_RGBA_EXPLICIT_ALPHA, and ATC_RGBA_INTERPOLATED_ALPHA
            if (!reader.seek_start(8)) return std::nullopt; // Skip magic + version + data type
            auto _extended_width = util::read_u16(reader, util::Endian::Big);
            if (!_extended_width) return std::nullopt;
            auto _extended_height = util::read_u16(reader, util::Endian::Big);
            if (!_extended_height) return std::nullopt;
            auto width = util::read_u16(reader, util::Endian::Big);
            if (!width) return std::nullopt;
            auto height = util::read_u16(reader, util::Endian::Big);
            if (!height) return std::nullopt;
            return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
        }
    }

    // Fallback: assume basic ATC dimensions at a standard location
    if (!reader.seek_start(4)) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Little);
    if (!height) return std::nullopt;
    auto width = util::read_u32(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    // Only check for PKM format with ATC data types
    // DDS files with ATC compression should be handled by the DDS format detector
    if (header.size() >= 8 && std::memcmp(header.data(), "PKM ", 4) == 0 &&
        ((header[4] == '1' && header[5] == '0') ||
         (header[4] == '2' && header[5] == '0'))) {
        uint16_t data_type = static_cast<uint16_t>((header[6] << 8) | header[7]);
        return data_type == 0x8C92 || data_type == 0x8C93 || data_type == 0x87EE;
    }
    return false;
}

std::optional<AtcCompression> detect_compression(Reader& reader) {
    // Check if it's a PKM format first
    uint8_t header[8];
    if (!reader.seek_start(0)) return std::nullopt;
    if (!reader.read_exact(header, 8)) return std::nullopt;

    if (std::memcmp(header, "PKM ", 4) == 0 &&
        ((header[4] == '1' && header[5] == '0') ||
         (header[4] == '2' && header[5] == '0'))) {
        uint16_t data_type = static_cast<uint16_t>((header[6] << 8) | header[7]);
        switch (data_type) {
            case 0x8C92: return AtcCompression::Rgb;              // ATC_RGB
            case 0x8C93: return AtcCompression::RgbaExplicit;     // ATC_RGBA_EXPLICIT_ALPHA
            case 0x87EE: return AtcCompression::RgbaInterpolated; // ATC_RGBA_INTERPOLATED_ALPHA
            default: return AtcCompression::Unknown;
        }
    }

    // Check if it's DDS format
    if (std::memcmp(header, "DDS ", 4) == 0) {
        // For DDS, we'd need to check the pixel format section for ATC FourCC.
        // This is a more complex check that would examine the DDS pixel format.
        return AtcCompression::Unknown; // Default for DDS-contained ATC
    }

    return AtcCompression::Unknown;
}

} // namespace imagesize::container::atc
