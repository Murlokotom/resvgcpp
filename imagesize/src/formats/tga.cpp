// Port of imagesize-0.15.0/src/formats/tga.rs

#include "formats/tga.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::formats::tga {

namespace {

std::optional<bool> is_tga(Reader& reader, uint8_t image_type, uint8_t colormap_type) {
    // Attempt to go to footer section. This also doubles as a size check since
    // if there aren't 18 bytes available it will return an error.
    if (!reader.seek_end(-18)) return std::nullopt;

    // Look for Version 2 TGA footer signature as it's the only concrete data to
    // verify it's a TGA
    uint8_t signature[18];
    if (!reader.read_exact(signature, 18)) return std::nullopt;

    // If signature is found then we should be confident it's a TGA.
    // We do not reset the seek here because size methods should be seeking
    // themselves as a first step anyway.
    if (std::memcmp(signature, "TRUEVISION-XFILE.\0", 18) == 0) return true;

    // Now we're into heuristic territory.

    // If image type is color mapped, then color map type must be set to 1
    if ((image_type == 1 || image_type == 9) && colormap_type != 1) return false;

    // Start reading the header information
    if (!reader.seek_start(3)) return std::nullopt;

    auto colormap_offset = util::read_u32(reader, util::Endian::Little);
    if (!colormap_offset) return std::nullopt;
    auto colormap_size = util::read_u8(reader);
    if (!colormap_size) return std::nullopt;

    // If there is no color map then assume that origin, length, and entry size
    // must be 0
    if (colormap_type == 0) {
        if (*colormap_offset != 0) return false;
        if (*colormap_size != 0) return false;
    }

    // Assume color map sizes must be a multiple of 8
    if (colormap_type == 1 && (*colormap_size != 0 && *colormap_size != 8 &&
                               *colormap_size != 16 && *colormap_size != 24 &&
                               *colormap_size != 32)) {
        return false;
    }

    if (!reader.seek_start(16)) return std::nullopt;
    auto pixel_size = util::read_u8(reader);
    if (!pixel_size) return std::nullopt;
    auto descriptor = util::read_u8(reader);
    if (!descriptor) return std::nullopt;
    uint8_t alpha_bits = *descriptor & 0x0F;

    // Reserved bit, must be set to 0
    if ((*descriptor & 0x10) != 0) return false;

    // Assume pixel size must be a multiple of 8
    if (*pixel_size != 8 && *pixel_size != 16 && *pixel_size != 24 && *pixel_size != 32) {
        return false;
    }

    // Verify that the alpha bits value makes sense given pixel size.
    // 8 and 24 bits have no alpha.
    if ((*pixel_size == 8 || *pixel_size == 24) && alpha_bits != 0) return false;

    // 16 bits can either have 0 or 1 bits of alpha
    if (*pixel_size == 16 && alpha_bits >= 2) return false;

    // 32 bits must have 8 bits of alpha, although I've seen one with 0?
    if (*pixel_size == 32 && (alpha_bits != 8 && alpha_bits != 0)) return false;

    return true;
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(12)) return std::nullopt;

    auto width = util::read_u16(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u16(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header, Reader& reader) {
    if (header.size() < 3) return false; // Rust would panic on header[2]
    // Do a naive check first to filter out any obviously non-TGA files
    uint8_t colormap_type = header[1];
    uint8_t image_type = header[2];

    // Check the image type (byte 2) to be one of the uncompressed or RLE
    // compressed types.
    if (image_type != 1 && image_type != 2 && image_type != 3 && image_type != 9 &&
        image_type != 10 && image_type != 11) {
        return false;
    }

    // Check that the colormap type (byte 1) is either 0 (no colormap) or 1
    // (colormap present).
    if (colormap_type >= 2) return false;

    auto r = is_tga(reader, image_type, colormap_type);
    return r.value_or(false);
}

} // namespace imagesize::formats::tga
