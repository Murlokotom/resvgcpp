// Port of imagesize-0.15.0/src/container/pkm.rs

#include "container/pkm.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::container::pkm {

namespace {

bool pkm_prefix_matches(std::span<const uint8_t> header) {
    if (header.size() < 6) return false;
    if (std::memcmp(header.data(), "PKM ", 4) != 0) return false;
    return (header[4] == '1' && header[5] == '0') ||
           (header[4] == '2' && header[5] == '0');
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    // ETC/EAC files are typically in PKM format
    // PKM header structure:
    // Magic: "PKM " (4 bytes)
    // Version: "10" or "20" (2 bytes)
    // Data type: 2 bytes (big-endian)
    // Extended width: 2 bytes (big-endian)
    // Extended height: 2 bytes (big-endian)
    // Original width: 2 bytes (big-endian)
    // Original height: 2 bytes (big-endian)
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

bool matches(std::span<const uint8_t> header) {
    // PKM format magic number followed by version
    return pkm_prefix_matches(header);
}

bool matches_eac(std::span<const uint8_t> header) {
    // PKM format with EAC-specific data types
    if (header.size() >= 8 && pkm_prefix_matches(header)) {
        // Check data type for EAC formats
        uint16_t data_type = static_cast<uint16_t>((header[6] << 8) | header[7]);
        return data_type >= 0x1608 && data_type <= 0x160B;
    }
    return false;
}

std::optional<PkmCompression> detect_compression(Reader& reader) {
    // Read the data type from PKM header to determine compression format
    if (!reader.seek_start(6)) return std::nullopt; // Skip magic and version
    auto data_type = util::read_u16(reader, util::Endian::Big);
    if (!data_type) return std::nullopt;

    switch (*data_type) {
        case 0x0000: return PkmCompression::Etc1; // ETC1_RGB_NO_MIPMAPS
        case 0x0001: return PkmCompression::Etc2; // ETC2PACKAGE_RGB_NO_MIPMAPS
        case 0x0002: return PkmCompression::Etc2A1; // ETC2PACKAGE_RGBA1_NO_MIPMAPS (alt)
        case 0x0003: return PkmCompression::Etc2A8; // ETC2PACKAGE_RGBA_NO_MIPMAPS_OLD
        case 0x0004: return PkmCompression::Etc2A1; // ETC2PACKAGE_RGBA1_NO_MIPMAPS (gen)
        case 0x0005: return PkmCompression::Etc2A8; // ETC2PACKAGE_RGBA_NO_MIPMAPS (gen)
        case 0x1608: return PkmCompression::EacRgSigned; // EAC_RG11_SIGNED_FORMAT
        case 0x1609: return PkmCompression::EacRSigned;  // EAC_R11_SIGNED_FORMAT
        case 0x160A: return PkmCompression::EacR;        // EAC_R11_UNSIGNED_FORMAT
        case 0x160B: return PkmCompression::EacRg;       // EAC_RG11_UNSIGNED_FORMAT
        default: return PkmCompression::Unknown;
    }
}

} // namespace imagesize::container::pkm
