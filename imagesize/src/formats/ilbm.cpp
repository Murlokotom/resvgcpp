// Port of imagesize-0.15.0/src/formats/ilbm.rs

#include "formats/ilbm.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::formats::ilbm {

std::optional<ImageSize> size(Reader& reader) {
    // skip the IFF header
    if (!reader.seek_start(12)) return std::nullopt;

    uint8_t chunk_id[4];

    for (;;) {
        if (!reader.read_exact(chunk_id, 4)) return std::nullopt;
        auto chunk_length = util::read_u32(reader, util::Endian::Big);
        if (!chunk_length) return std::nullopt;
        int64_t len = static_cast<int64_t>(*chunk_length);

        if (std::memcmp(chunk_id, "BMHD", 4) == 0) {
            auto width = util::read_u16(reader, util::Endian::Big);
            if (!width) return std::nullopt;
            auto height = util::read_u16(reader, util::Endian::Big);
            if (!height) return std::nullopt;
            return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
        }

        // the BMHD chunk must occur before the BODY chunk
        if (std::memcmp(chunk_id, "BODY", 4) == 0) return std::nullopt;

        // skip over the chunk; chunks of odd length have a padding byte
        if (!reader.seek_current(len + len % 2)) return std::nullopt;
    }
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 12 && std::memcmp(header.data(), "FORM", 4) == 0 &&
           (std::memcmp(header.data() + 8, "ILBM", 4) == 0 ||
            std::memcmp(header.data() + 8, "PBM ", 4) == 0);
}

} // namespace imagesize::formats::ilbm
