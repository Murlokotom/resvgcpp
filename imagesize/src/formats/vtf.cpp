// Port of imagesize-0.15.0/src/formats/vtf.rs
/*
Rust source (reference, imagesize/src/formats/vtf.rs):

pub fn size<R: BufRead + Seek>(reader: &mut R) -> ImageResult<ImageSize> {
    reader.seek(SeekFrom::Start(16))?;
    Ok(ImageSize {
        width: read_u16(reader, &Endian::Little)? as usize,
        height: read_u16(reader, &Endian::Little)? as usize,
    })
}
pub fn matches(header: &[u8]) -> bool { header.starts_with(b"VTF\0") }
*/

#include "formats/vtf.hpp"

#include "util.hpp"

namespace imagesize::formats::vtf {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(16)) return std::nullopt;

    auto width = util::read_u16(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u16(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 4 && header[0] == 'V' && header[1] == 'T' && header[2] == 'F' &&
           header[3] == 0;
}

} // namespace imagesize::formats::vtf
