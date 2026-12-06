// Port of imagesize-0.15.0/src/formats/ico.rs

#include "formats/ico.hpp"

#include <vector>

#include "util.hpp"

namespace imagesize::formats::ico {

namespace {

/// Reads two bytes to determine an individual image's size within an ICO.
std::optional<ImageSize> ico_image_size(Reader& reader) {
    // ICO dimensions are 1-256 pixels, with a byte value of 0 representing 256.
    // Rust `wrapping_sub(1) as usize + 1`: 0 -> 256, 1 -> 1, 2 -> 2, ...
    auto w = util::read_u8(reader);
    if (!w) return std::nullopt;
    auto h = util::read_u8(reader);
    if (!h) return std::nullopt;
    size_t width = static_cast<uint8_t>(*w - 1) + 1u;
    size_t height = static_cast<uint8_t>(*h - 1) + 1u;
    return ImageSize{width, height};
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(4)) return std::nullopt;
    auto img_count = util::read_u16(reader, util::Endian::Little);
    if (!img_count) return std::nullopt;
    std::vector<ImageSize> sizes;
    sizes.reserve(*img_count);

    for (uint16_t i = 0; i < *img_count; ++i) {
        auto size = ico_image_size(reader);
        if (!size) {
            // if we don't have all the bytes of the headers, just
            // return the largest one found so far
            break;
        }
        sizes.push_back(*size);
        // each ICONDIRENTRY (image header) is 16 bytes, skip the last 14
        if (!reader.seek_current(14)) return std::nullopt;
    }

    if (sizes.empty()) return std::nullopt;
    ImageSize largest = sizes[0];
    for (const auto& s : sizes) {
        // Rust `max()` on ImageSize (Ord by area); ties keep the later element
        // because `Iterator::max` returns the last maximum.
        if (!(s < largest)) largest = s;
    }
    return largest;
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 4 && header[0] == 0 && header[1] == 0 && header[2] == 1 &&
           header[3] == 0;
}

} // namespace imagesize::formats::ico
