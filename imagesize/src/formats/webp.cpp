// Port of imagesize-0.15.0/src/formats/webp.rs

#include "formats/webp.hpp"

#include <algorithm>
#include <cstring>

#include "util.hpp"

namespace imagesize::formats::webp {

namespace {

std::optional<ImageSize> webp_vp8x_size(Reader& reader) {
    if (!reader.seek_start(0x18)) return std::nullopt;

    auto width = util::read_u24(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u24(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width) + 1, static_cast<size_t>(*height) + 1};
}

std::optional<ImageSize> webp_vp8l_size(Reader& reader) {
    if (!reader.seek_start(0x15)) return std::nullopt;

    auto dims = util::read_u32(reader, util::Endian::Little);
    if (!dims) return std::nullopt;

    return ImageSize{static_cast<size_t>(*dims & 0x3FFF) + 1,
                     static_cast<size_t>((*dims >> 14) & 0x3FFF) + 1};
}

std::optional<ImageSize> webp_vp8_size(Reader& reader) {
    if (!reader.seek_start(0x1A)) return std::nullopt;

    auto width = util::read_u16(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u16(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    uint8_t buffer[4];
    if (!reader.read_exact(buffer, 4)) return std::nullopt;

    if (buffer[3] == ' ') {
        return webp_vp8_size(reader);
    } else if (buffer[3] == 'L') {
        return webp_vp8l_size(reader);
    } else if (buffer[3] == 'X') {
        return webp_vp8x_size(reader);
    }
    return std::nullopt;
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 12 && std::memcmp(header.data(), "RIFF", 4) == 0 &&
           std::memcmp(header.data() + 8, "WEBP", 4) == 0;
}

} // namespace imagesize::formats::webp
