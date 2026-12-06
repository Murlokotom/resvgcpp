// Port of imagesize-0.15.0/src/formats/gif.rs

#include "formats/gif.hpp"

#include <algorithm>

#include "util.hpp"

namespace imagesize::formats::gif {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(6)) return std::nullopt;

    auto width = util::read_u16(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u16(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kMagic[] = {'G', 'I', 'F', '8'};
    return header.size() >= 4 && std::equal(kMagic, kMagic + 4, header.begin());
}

} // namespace imagesize::formats::gif
