// Port of imagesize-0.15.0/src/formats/bmp.rs
/*
Rust source (reference, imagesize/src/formats/bmp.rs):

pub fn size<R: BufRead + Seek>(reader: &mut R) -> ImageResult<ImageSize> {
    reader.seek(SeekFrom::Start(0x12))?;
    Ok(ImageSize {
        width: read_u32(reader, &Endian::Little)? as usize,
        height: read_u32(reader, &Endian::Little)? as usize,
    })
}
pub fn matches(header: &[u8]) -> bool { header.starts_with(b"\x42\x4D") }
*/

#include "formats/bmp.hpp"

#include "util.hpp"

namespace imagesize::formats::bmp {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(0x12)) return std::nullopt;

    auto width = util::read_u32(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u32(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 2 && header[0] == 0x42 && header[1] == 0x4D;
}

} // namespace imagesize::formats::bmp
