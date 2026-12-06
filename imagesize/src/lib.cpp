// Port of imagesize-0.15.0/src/lib.rs
/*
Rust source (reference, imagesize/src/lib.rs): see rust-libs/imagesize-0.15.0/src/lib.rs.
The module is a thin dispatcher; each `ImageType::reader_size` arm calls the
matching `formats::*::size` / `container::*::size` function.
*/

#include "lib.hpp"

#include <fstream>
#include <iterator>
#include <vector>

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
#include "formats/mod.hpp"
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

namespace imagesize {

using container::atc::AtcCompression;
using container::dds::DdsCompression;
using container::heif::Compression;
using container::pkm::PkmCompression;
using container::pvrtc::PvrtcCompression;

std::optional<CompressionFamily> ImageType::compression_family() const {
    switch (kind) {
        case Kind::Dds:
            switch (static_cast<DdsCompression>(compression)) {
                case DdsCompression::Bc1:
                case DdsCompression::Bc2:
                case DdsCompression::Bc3:
                case DdsCompression::Bc4:
                case DdsCompression::Bc5:
                case DdsCompression::Bc6h:
                case DdsCompression::Bc7:
                    return CompressionFamily::BlockCompression;
                case DdsCompression::Rgba32:
                case DdsCompression::Rgb24:
                    return CompressionFamily::Uncompressed;
                case DdsCompression::Unknown:
                    return std::nullopt;
            }
            return std::nullopt;

        case Kind::Etc2:
        case Kind::Eac:
            switch (static_cast<PkmCompression>(compression)) {
                case PkmCompression::Etc1:
                case PkmCompression::Etc2:
                case PkmCompression::Etc2A1:
                case PkmCompression::Etc2A8:
                    return CompressionFamily::Etc;
                case PkmCompression::EacR:
                case PkmCompression::EacRg:
                case PkmCompression::EacRSigned:
                case PkmCompression::EacRgSigned:
                    return CompressionFamily::Eac;
                case PkmCompression::Unknown:
                    return std::nullopt;
            }
            return std::nullopt;

        case Kind::Pvrtc:
            switch (static_cast<PvrtcCompression>(compression)) {
                case PvrtcCompression::Pvrtc2BppRgb:
                case PvrtcCompression::Pvrtc2BppRgba:
                case PvrtcCompression::Pvrtc4BppRgb:
                case PvrtcCompression::Pvrtc4BppRgba:
                    return CompressionFamily::Pvrtc;
                case PvrtcCompression::Etc2Rgb:
                case PvrtcCompression::Etc2Rgba:
                case PvrtcCompression::Etc2RgbA1:
                    return CompressionFamily::Etc;
                case PvrtcCompression::EacR11:
                case PvrtcCompression::EacRg11:
                    return CompressionFamily::Eac;
                case PvrtcCompression::Unknown:
                    return std::nullopt;
            }
            return std::nullopt;

        case Kind::Atc:
            return CompressionFamily::Atc;

        case Kind::Astc:
            return CompressionFamily::Astc;

        // Simple formats don't have compression families
        default:
            return std::nullopt;
    }
}

bool ImageType::is_block_compressed() const {
    auto family = compression_family();
    return family.has_value() && *family == CompressionFamily::BlockCompression;
}

std::optional<const char*> ImageType::container_format() const {
    switch (kind) {
        case Kind::Dds:
            return "DDS";
        case Kind::Etc2:
        case Kind::Eac:
            return "PKM";
        case Kind::Pvrtc:
            return "PowerVR";
        case Kind::Atc:
            return "PKM"; // ATC typically uses PKM containers
        case Kind::Astc:
            return "ASTC"; // Direct ASTC format
        case Kind::Heif:
            return "HEIF";
        case Kind::Ktx2:
            return "KTX2";
        // Simple formats don't have containers
        default:
            return std::nullopt;
    }
}

bool ImageType::is_multi_compression_container() const {
    switch (kind) {
        case Kind::Dds:
            return true; // DDS supports BC1-7, RGBA, etc.
        case Kind::Pvrtc:
            return true; // PowerVR supports PVRTC, ETC2, EAC
        case Kind::Ktx2:
            return true; // KTX2 supports many formats
        default:
            return false;
    }
}

std::optional<ImageSize> ImageType::reader_size(Reader& reader) const {
    switch (kind) {
        case Kind::Aseprite: return formats::aesprite::size(reader);
        case Kind::Astc: return formats::astc::size(reader);
        case Kind::Atc: return container::atc::size(reader);
        case Kind::Bmp: return formats::bmp::size(reader);
        case Kind::Dds: return container::dds::size(reader);
        case Kind::Eac: return container::pkm::size(reader);
        case Kind::Etc2: return container::pkm::size(reader);
        case Kind::Exr: return formats::exr::size(reader);
        case Kind::Farbfeld: return formats::farbfeld::size(reader);
        case Kind::Gif: return formats::gif::size(reader);
        case Kind::Hdr: return formats::hdr::size(reader);
        case Kind::Heif: return container::heif::size(reader);
        case Kind::Ico: return formats::ico::size(reader);
        case Kind::Ilbm: return formats::ilbm::size(reader);
        case Kind::Jpeg: return formats::jpeg::size(reader);
        case Kind::Jxl: return formats::jxl::size(reader);
        case Kind::Ktx2: return formats::ktx2::size(reader);
        case Kind::Png: return formats::png::size(reader);
        case Kind::Pnm: return formats::pnm::size(reader);
        case Kind::Pvrtc: return container::pvrtc::size(reader);
        case Kind::Psd: return formats::psd::size(reader);
        case Kind::Qoi: return formats::qoi::size(reader);
        case Kind::Tga: return formats::tga::size(reader);
        case Kind::Tiff: return formats::tiff::size(reader);
        case Kind::Vtf: return formats::vtf::size(reader);
        case Kind::Webp: return formats::webp::size(reader);
    }
    return std::nullopt;
}

std::optional<ImageType> image_type(std::span<const uint8_t> header) {
    Reader reader(header);
    return formats::image_type(reader);
}

std::optional<ImageSize> size(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>());
    return reader_size(Reader(std::span<const uint8_t>(data.data(), data.size())));
}

std::optional<ImageSize> blob_size(std::span<const uint8_t> data) {
    Reader reader(data);
    return reader_size(reader);
}

std::optional<ImageSize> reader_size(Reader reader) {
    // `formats::image_type` advances the cursor past the 12-byte header, exactly
    // like Rust's `reader_type(&mut reader)`; the size read continues from there.
    auto t = formats::image_type(reader);
    if (!t) return std::nullopt;
    return t->reader_size(reader);
}

std::optional<ImageType> reader_type(Reader reader) {
    return formats::image_type(reader);
}

} // namespace imagesize
