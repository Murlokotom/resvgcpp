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
#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "lib.hpp"

namespace imagesize::formats::psd {

std::optional<ImageSize> size(Reader& reader);
bool matches(std::span<const uint8_t> header);

} // namespace imagesize::formats::psd
