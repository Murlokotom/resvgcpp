// Port of imagesize-0.15.0/src/formats/tiff.rs

#include "formats/tiff.hpp"

#include <cstring>
#include <vector>

#include "util.hpp"

namespace imagesize::formats::tiff {

namespace {

enum class Type { Tiff, BigTiff };

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(0)) return std::nullopt;

    uint8_t endian_marker[2];
    if (!reader.read_exact(endian_marker, 2)) return std::nullopt;

    // Get the endianness which determines how we read the input
    util::Endian endianness;
    if (endian_marker[0] == 'I' && endian_marker[1] == 'I') {
        endianness = util::Endian::Little;
    } else if (endian_marker[0] == 'M' && endian_marker[1] == 'M') {
        endianness = util::Endian::Big;
    } else {
        // Shouldn't get here by normal means, but handle invalid header anyway
        return std::nullopt;
    }

    auto type_marker = util::read_u16(reader, endianness);
    if (!type_marker) return std::nullopt;
    Type tiff_type;
    if (*type_marker == 42) {
        tiff_type = Type::Tiff;
    } else if (*type_marker == 43) {
        tiff_type = Type::BigTiff;
    } else {
        return std::nullopt;
    }

    if (tiff_type == Type::BigTiff) {
        // http://bigtiff.org/ describes the BigTIFF header additions as
        // constants 8 and 0.
        auto offset_bytesize = util::read_u16(reader, endianness);
        if (!offset_bytesize) return std::nullopt;
        if (*offset_bytesize != 8) return std::nullopt;
        auto extra_field = util::read_u16(reader, endianness);
        if (!extra_field) return std::nullopt;
        if (*extra_field != 0) return std::nullopt;
    }

    // Read the IFD offset from the header
    uint64_t ifd_offset;
    if (tiff_type == Type::Tiff) {
        auto v = util::read_u32(reader, endianness);
        if (!v) return std::nullopt;
        ifd_offset = *v;
    } else {
        auto v = util::read_u64(reader, endianness);
        if (!v) return std::nullopt;
        ifd_offset = *v;
    }

    // IFD offset cannot be 0
    if (ifd_offset == 0) return std::nullopt;

    // Jump to the IFD offset
    if (!reader.seek_start(ifd_offset)) return std::nullopt;

    // Read how many IFD records there are
    uint64_t ifd_count;
    if (tiff_type == Type::Tiff) {
        auto v = util::read_u16(reader, endianness);
        if (!v) return std::nullopt;
        ifd_count = *v;
    } else {
        auto v = util::read_u64(reader, endianness);
        if (!v) return std::nullopt;
        ifd_count = *v;
    }

    bool has_width = false, has_height = false;
    uint32_t width = 0, height = 0;

    for (uint64_t i = 0; i < ifd_count; ++i) {
        auto tag = util::read_u16(reader, endianness);
        if (!tag) return std::nullopt;
        auto kind = util::read_u16(reader, endianness);
        if (!kind) return std::nullopt;
        if (tiff_type == Type::Tiff) {
            auto v = util::read_u32(reader, endianness);
            if (!v) return std::nullopt;
        } else {
            auto v = util::read_u64(reader, endianness);
            if (!v) return std::nullopt;
        }

        size_t value_bytes;
        switch (*kind) {
            // BYTE | ASCII | SBYTE | UNDEFINED
            case 1: case 2: case 6: case 7: value_bytes = 1; break;
            // SHORT | SSHORT
            case 3: case 8: value_bytes = 2; break;
            // LONG | SLONG | FLOAT | IFD
            case 4: case 9: case 11: case 13: value_bytes = 4; break;
            // RATIONAL | SRATIONAL
            case 5: case 10: value_bytes = 4 * 2; break;
            // DOUBLE
            case 12: value_bytes = 8; break;
            // BigTiff only: LONG8 | SLONG8 | IFD8
            case 16: case 17: case 18:
                if (tiff_type == Type::Tiff) return std::nullopt;
                value_bytes = 8;
                break;
            // Anything else is invalid
            default: return std::nullopt;
        }

        uint8_t value_buffer[8] = {};
        size_t ifd_value_length = tiff_type == Type::Tiff ? 4 : 8;
        size_t bytes_loaded = reader.read(value_buffer, ifd_value_length);
        if (bytes_loaded != ifd_value_length) return std::nullopt;

        bool have_value = false;
        uint32_t value = 0;
        if (value_bytes == 2) {
            Reader r(std::span<const uint8_t>(value_buffer, 4));
            auto v = util::read_u16(r, endianness);
            if (!v) return std::nullopt;
            value = *v;
            have_value = true;
        } else if (value_bytes == 4) {
            Reader r(std::span<const uint8_t>(value_buffer, 4));
            auto v = util::read_u32(r, endianness);
            if (!v) return std::nullopt;
            value = *v;
            have_value = true;
        }

        // Tag 0x100 is the image width, 0x101 is image height
        if (*tag == 0x100) {
            if (have_value) { width = value; has_width = true; }
            else { has_width = false; }
        } else if (*tag == 0x101) {
            if (have_value) { height = value; has_height = true; }
            else { has_height = false; }
        }

        // If we've read both values we need, return the data
        if (has_width && has_height) {
            return ImageSize{static_cast<size_t>(width), static_cast<size_t>(height)};
        }
    }

    // If no width/height pair was found return invalid data
    return std::nullopt;
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kTypeMarkers[] = {0x2A, 0x2B};
    if (header.size() < 4) return false;
    bool ii = header[0] == 'I' && header[1] == 'I';
    bool mm = header[0] == 'M' && header[1] == 'M';
    if (ii) {
        return (header[2] == kTypeMarkers[0] || header[2] == kTypeMarkers[1]) && header[3] == 0;
    }
    if (mm) {
        return header[2] == 0 && (header[3] == kTypeMarkers[0] || header[3] == kTypeMarkers[1]);
    }
    return false;
}

} // namespace imagesize::formats::tiff
