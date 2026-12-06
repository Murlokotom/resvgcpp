// Port of imagesize-0.15.0/src/lib.rs
//
// C++ deviations:
// * Rust returns `ImageResult<T> = Result<T, ImageError>`; the C++ port returns
//   `std::optional<T>`, because every consumer in resvg does `.ok()?` and
//   therefore treats all error kinds identically. `ImageError` is kept below as
//   documentation of the Rust error set but is not produced.
// * `ImageType` variants that carry a payload (`Dds`, `Eac`, `Etc2`, `Atc`,
//   `Pvrtc`, `Heif`) are modelled as a tag `Kind` plus an `int compression`
//   holding the payload enum value (see container/*.hpp). Rust enums with
//   payloads are modelled as tag + payload per project convention.
// * Rust `BufRead + Seek` is replaced by `Reader` (an in-memory cursor).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace imagesize {

// Rust `u128` (used by `util::read_bits` for the JPEG XL header).
#if defined(__SIZEOF_INT128__)
__extension__ typedef unsigned __int128 uint128_t;
#endif

/// An Error type used in failure cases.
///
/// Kept for 1:1 documentation of `lib.rs`; the C++ port reports failures as
/// `std::nullopt` (see file header).
enum class ImageErrorKind {
    /// Used when the given data is not a supported format.
    NotSupported,
    /// Used when the image has an invalid format.
    CorruptedImage,
    /// Used when an IoError occurs when trying to read the given data.
    IoError,
};

/// Groups related compression algorithms regardless of their container format.
enum class CompressionFamily {
    BlockCompression,
    Etc,
    Eac,
    Pvrtc,
    Astc,
    Atc,
    Uncompressed,
};

/// Holds the size information of an image.
struct ImageSize {
    /// Width of an image in pixels.
    size_t width = 0;
    /// Height of an image in pixels.
    size_t height = 0;

    bool operator==(const ImageSize&) const = default;

    /// Rust `impl Ord for ImageSize`: compares by area.
    bool operator<(const ImageSize& other) const {
        return (width * height) < (other.width * other.height);
    }
};

/// Types of image formats that this crate can identify.
struct ImageType {
    enum class Kind {
        Aseprite, // aesprite
        Astc,     // astc
        Atc,      // atc
        Bmp,      // bmp
        Dds,      // dds
        Eac,      // eac
        Etc2,     // etc2
        Exr,      // exr
        Farbfeld, // farbfeld
        Gif,      // gif
        Hdr,      // hdr
        Heif,     // heif
        Ico,      // ico
        Ilbm,     // ilbm
        Jpeg,     // jpeg
        Jxl,      // jxl
        Ktx2,     // ktx2
        Png,      // png
        Pnm,      // pnm
        Pvrtc,    // pvrtc
        Psd,      // psd
        Qoi,      // qoi
        Tga,      // tga
        Tiff,     // tiff
        Vtf,      // vtf
        Webp,     // webp
    };

    Kind kind = Kind::Png;
    /// Payload for `Atc`/`Dds`/`Eac`/`Etc2`/`Pvrtc`/`Heif` (Rust enum payload).
    int compression = 0;

    bool operator==(const ImageType&) const = default;

    /// Returns the compression family for texture formats.
    std::optional<CompressionFamily> compression_family() const;
    /// Returns true if the image uses block compression (BC/DXT family).
    bool is_block_compressed() const;
    /// Returns the container format name for texture formats.
    std::optional<const char*> container_format() const;
    /// Returns true if the image format supports multiple compression types
    /// within the same container.
    bool is_multi_compression_container() const;
    /// Calls the correct image size method based on the image type.
    std::optional<ImageSize> reader_size(class Reader& reader) const;
};

/// An in-memory replacement for Rust's `BufRead + Seek` (`std::io::Cursor`).
///
/// The position is allowed to move past the end (like `Cursor::seek`); reads
/// then fail. Rust `SeekFrom` is modelled by the three `seek_*` methods.
class Reader {
public:
    explicit Reader(std::span<const uint8_t> data) : data_(data) {}

    const uint8_t* data() const { return data_.data(); }
    size_t len() const { return data_.size(); }
    size_t stream_position() const { return pos_; }

    /// `SeekFrom::Start(pos)`
    bool seek_start(uint64_t pos) {
        if (pos > static_cast<uint64_t>(INT64_MAX)) return false;
        pos_ = static_cast<size_t>(pos);
        return true;
    }
    /// `SeekFrom::Current(diff)`
    bool seek_current(int64_t diff) {
        int64_t p = static_cast<int64_t>(pos_) + diff;
        if (p < 0) return false;
        pos_ = static_cast<size_t>(p);
        return true;
    }
    /// `SeekFrom::End(diff)`
    bool seek_end(int64_t diff) {
        int64_t p = static_cast<int64_t>(data_.size()) + diff;
        if (p < 0) return false;
        pos_ = static_cast<size_t>(p);
        return true;
    }

    /// `read_exact` — false when fewer than `n` bytes remain.
    bool read_exact(uint8_t* out, size_t n) {
        if (pos_ > data_.size() || data_.size() - pos_ < n) return false;
        for (size_t i = 0; i < n; ++i) out[i] = data_[pos_ + i];
        pos_ += n;
        return true;
    }

    /// `Read::read` — returns the number of bytes copied (0 at EOF).
    size_t read(uint8_t* out, size_t n) {
        size_t avail = pos_ >= data_.size() ? 0 : data_.size() - pos_;
        size_t k = n < avail ? n : avail;
        for (size_t i = 0; i < k; ++i) out[i] = data_[pos_ + i];
        pos_ += k;
        return k;
    }

private:
    std::span<const uint8_t> data_;
    size_t pos_ = 0;
};

/// Get the image type from a header.
std::optional<ImageType> image_type(std::span<const uint8_t> header);

/// Get the image size from a local file.
std::optional<ImageSize> size(const std::string& path);

/// Get the image size from a block of raw data.
std::optional<ImageSize> blob_size(std::span<const uint8_t> data);

/// Get the image size from a reader.
std::optional<ImageSize> reader_size(Reader reader);

/// Get the image type from a reader.
std::optional<ImageType> reader_type(Reader reader);

} // namespace imagesize
