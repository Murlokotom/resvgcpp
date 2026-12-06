// Port of imagesize-0.15.0/src/formats/png.rs

#include "formats/png.hpp"

#include "util.hpp"

namespace imagesize::formats::png {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(0x10)) return std::nullopt;

    auto width = util::read_u32(reader, util::Endian::Big);
    if (!width) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Big);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kMagic[] = {0x89, 'P', 'N', 'G'};
    return header.size() >= 4 && std::equal(kMagic, kMagic + 4, header.begin());
}

} // namespace imagesize::formats::png
