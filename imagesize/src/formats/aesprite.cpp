// Port of imagesize-0.15.0/src/formats/aesprite.rs
/*
Rust source (reference, imagesize/src/formats/aesprite.rs):

pub fn size<R: BufRead + Seek>(reader: &mut R) -> ImageResult<ImageSize> {
    // aseprite header: https://github.com/aseprite/aseprite/blob/main/docs/ase-file-specs.md#header
    reader.seek(SeekFrom::Start(0x8))?;

    Ok(ImageSize {
        width: read_u16(reader, &Endian::Little)? as usize,
        height: read_u16(reader, &Endian::Little)? as usize,
    })
}

pub fn matches(header: &[u8]) -> bool {
    header.len() >= 12 && &header[4..6] == b"\xE0\xA5"
}
*/

#include "formats/aesprite.hpp"

#include "util.hpp"

namespace imagesize::formats::aesprite {

std::optional<ImageSize> size(Reader& reader) {
    // aseprite header: https://github.com/aseprite/aseprite/blob/main/docs/ase-file-specs.md#header
    if (!reader.seek_start(0x8)) return std::nullopt;

    auto width = util::read_u16(reader, util::Endian::Little);
    if (!width) return std::nullopt;
    auto height = util::read_u16(reader, util::Endian::Little);
    if (!height) return std::nullopt;

    return ImageSize{static_cast<size_t>(*width), static_cast<size_t>(*height)};
}

bool matches(std::span<const uint8_t> header) {
    return header.size() >= 12 && header[4] == 0xE0 && header[5] == 0xA5;
}

} // namespace imagesize::formats::aesprite
