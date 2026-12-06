// Port of imagesize-0.15.0/src/formats/mod.rs

#include "formats/mod.hpp"

#include "formats/aesprite.hpp"
#include "formats/astc.hpp"
#include "formats/bmp.hpp"
#include "formats/exr.hpp"
#include "formats/farbfeld.hpp"
#include "formats/gif.hpp"
#include "formats/hdr.hpp"
#include "formats/ico.hpp"
#include "formats/ilbm.hpp"
#include "formats/jpeg.hpp"
#include "formats/jxl.hpp"
#include "formats/ktx2.hpp"
#include "formats/png.hpp"
#include "formats/pnm.hpp"
#include "formats/psd.hpp"
#include "formats/qoi.hpp"
#include "formats/tga.hpp"
#include "formats/tiff.hpp"
#include "formats/vtf.hpp"
#include "formats/webp.hpp"

#include "container/atc.hpp"
#include "container/dds.hpp"
#include "container/heif.hpp"
#include "container/pkm.hpp"
#include "container/pvrtc.hpp"

namespace imagesize::formats {

std::optional<ImageType> image_type(Reader& reader) {
    uint8_t header_buf[12] = {};
    if (!reader.read_exact(header_buf, 12)) return std::nullopt;
    std::span<const uint8_t> header(header_buf, 12);

    // Currently there are no formats where 1 byte is enough to determine format
    // (header is always 12 bytes here, so `header.len() < 2` never triggers).

    // This is vaguely organized in what I assume are the most commonly used
    // formats. I don't know how much this matters for actual execution time.

    if (jpeg::matches(header)) return ImageType{ImageType::Kind::Jpeg, 0};
    if (png::matches(header)) return ImageType{ImageType::Kind::Png, 0};
    if (gif::matches(header)) return ImageType{ImageType::Kind::Gif, 0};
    if (tiff::matches(header)) return ImageType{ImageType::Kind::Tiff, 0};
    if (webp::matches(header)) return ImageType{ImageType::Kind::Webp, 0};

    if (auto c = container::heif::matches(header, reader)) {
        return ImageType{ImageType::Kind::Heif, static_cast<int>(*c)};
    }

    if (jxl::matches(header)) return ImageType{ImageType::Kind::Jxl, 0};
    if (bmp::matches(header)) return ImageType{ImageType::Kind::Bmp, 0};
    if (psd::matches(header)) return ImageType{ImageType::Kind::Psd, 0};
    if (ico::matches(header)) return ImageType{ImageType::Kind::Ico, 0};
    if (aesprite::matches(header)) return ImageType{ImageType::Kind::Aseprite, 0};
    if (astc::matches(header)) return ImageType{ImageType::Kind::Astc, 0};

    if (container::atc::matches(header)) {
        auto compression = container::atc::detect_compression(reader)
                               .value_or(container::atc::AtcCompression::Unknown);
        return ImageType{ImageType::Kind::Atc, static_cast<int>(compression)};
    }

    if (container::pvrtc::matches(header)) {
        auto compression = container::pvrtc::detect_compression(reader)
                               .value_or(container::pvrtc::PvrtcCompression::Unknown);
        return ImageType{ImageType::Kind::Pvrtc, static_cast<int>(compression)};
    }

    // Check EAC before ETC2 since EAC is more specific
    if (container::pkm::matches_eac(header)) {
        auto compression = container::pkm::detect_compression(reader)
                               .value_or(container::pkm::PkmCompression::Unknown);
        return ImageType{ImageType::Kind::Eac, static_cast<int>(compression)};
    }

    if (container::pkm::matches(header)) {
        auto compression = container::pkm::detect_compression(reader)
                               .value_or(container::pkm::PkmCompression::Unknown);
        return ImageType{ImageType::Kind::Etc2, static_cast<int>(compression)};
    }

    if (exr::matches(header)) return ImageType{ImageType::Kind::Exr, 0};
    if (hdr::matches(header)) return ImageType{ImageType::Kind::Hdr, 0};

    if (container::dds::matches(header)) {
        auto compression = container::dds::detect_compression(reader)
                               .value_or(container::dds::DdsCompression::Unknown);
        return ImageType{ImageType::Kind::Dds, static_cast<int>(compression)};
    }

    if (ktx2::matches(header)) return ImageType{ImageType::Kind::Ktx2, 0};
    if (qoi::matches(header)) return ImageType{ImageType::Kind::Qoi, 0};
    if (farbfeld::matches(header)) return ImageType{ImageType::Kind::Farbfeld, 0};
    if (pnm::matches(header)) return ImageType{ImageType::Kind::Pnm, 0};
    if (vtf::matches(header)) return ImageType{ImageType::Kind::Vtf, 0};
    if (ilbm::matches(header)) return ImageType{ImageType::Kind::Ilbm, 0};

    // Keep TGA last because it has the highest probability of false positives
    if (tga::matches(header, reader)) return ImageType{ImageType::Kind::Tga, 0};

    return std::nullopt;
}

} // namespace imagesize::formats
