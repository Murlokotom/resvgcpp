// Port of imagesize-0.15.0/src/formats/psd.rs
/*
Rust source (reference, imagesize/src/formats/psd.rs):

pub fn size<R: BufRead + Seek>(reader: &mut R) -> ImageResult<ImageSize> {
    reader.seek(SeekFrom::Start(0x0E))?;
    Ok(ImageSize {
        height: read_u32(reader, &Endian::Big)? as usize,
        width: read_u32(reader, &Endian::Big)? as usize,
    })
}
pub fn matches(header: &[u8]) -> bool { header.starts_with(b"8BPS") }
*/

#include "formats/psd.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::formats::psd {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(0x0E)) return std::nullopt;

    auto height = util::read_u32(reader, util::Endian::Big);
    if (!height) return std::nullopt;
    auto width = util::read_u32(reader, util::Endian::Big);
    if (!width) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 4 && std::memcmp(header.data(), "8BPS", 4) == 0;
}

} // namespace imagesize::formats::psd
