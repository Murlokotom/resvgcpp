// Port of imagesize-0.15.0/src/formats/farbfeld.rs
/*
Rust source (reference, imagesize/src/formats/farbfeld.rs):

pub fn size<R: BufRead + Seek>(reader: &mut R) -> ImageResult<ImageSize> {
    reader.seek(SeekFrom::Start(8))?;
    Ok(ImageSize {
        width: read_u32(reader, &Endian::Big)? as usize,
        height: read_u32(reader, &Endian::Big)? as usize,
    })
}
pub fn matches(header: &[u8]) -> bool { header.starts_with(b"farbfeld") }
*/

#include "formats/farbfeld.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::formats::farbfeld {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(8)) return std::nullopt;

    auto width = util::read_u32(reader, util::Endian::Big);
    if (!width) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Big);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 8 && std::memcmp(header.data(), "farbfeld", 8) == 0;
}

} // namespace imagesize::formats::farbfeld
