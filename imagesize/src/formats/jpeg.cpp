// Port of imagesize-0.15.0/src/formats/jpeg.rs

#include "formats/jpeg.hpp"

#include <algorithm>

#include "util.hpp"

namespace imagesize::formats::jpeg {

std::optional<ImageSize> size(Reader& reader) {
    uint8_t marker[2];
    int32_t depth = 0;

    //  Go to the first tag after FF D8
    if (!reader.seek_start(2)) return std::nullopt;

    for (;;) {
        //  Read current marker (FF XX)
        if (!reader.read_exact(marker, 2)) return std::nullopt;

        if (marker[0] != 0xFF) {
            //  Did not read a marker. Assume image is corrupt.
            return std::nullopt;
        }

        uint8_t page = marker[1];

        //  Check for valid SOFn markers. C4, C8, and CC aren't dimension markers.
        if ((page >= 0xC0 && page <= 0xC3) || (page >= 0xC5 && page <= 0xC7) ||
            (page >= 0xC9 && page <= 0xCB) || (page >= 0xCD && page <= 0xCF)) {
            //  Only get outside image size
            if (depth == 0) {
                //  Correct marker, go forward 3 bytes so we're at height offset
                if (!reader.seek_current(3)) return std::nullopt;
                break;
            }
        } else if (page == 0xD8) {
            depth += 1;
        } else if (page == 0xD9) {
            depth -= 1;
            if (depth < 0) return std::nullopt;
        }

        //  Read the marker length and skip over it entirely
        auto page_size = util::read_u16(reader, util::Endian::Big);
        if (!page_size) return std::nullopt;
        if (!reader.seek_current(static_cast<int64_t>(*page_size) - 2)) return std::nullopt;
    }

    auto height = util::read_u16(reader, util::Endian::Big);
    if (!height) return std::nullopt;
    auto width = util::read_u16(reader, util::Endian::Big);
    if (!width) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kMagic[] = {0xFF, 0xD8, 0xFF};
    return header.size() >= 3 && std::equal(kMagic, kMagic + 3, header.begin());
}

} // namespace imagesize::formats::jpeg
