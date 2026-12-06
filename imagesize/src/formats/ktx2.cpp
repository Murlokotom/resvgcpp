// Port of imagesize-0.15.0/src/formats/ktx2.rs

#include "formats/ktx2.hpp"

#include <algorithm>

#include "util.hpp"

namespace imagesize::formats::ktx2 {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(20)) return std::nullopt;

    auto width = util::read_u32(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kIdentifier[] = {0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32,
                                             0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};
    return header.size() >= 12 && std::equal(kIdentifier, kIdentifier + 12, header.begin());
}

} // namespace imagesize::formats::ktx2
