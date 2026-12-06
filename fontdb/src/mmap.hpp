// Port of the `memmap2` file mapping that fontdb 0.24 uses for
// `load_font_file` (`memmap-fonts` feature, on by default in the reference
// c-api build).
//
// Why it matters: reading a 7.3 MB colour-emoji font with fread costs ~4.6 ms on
// this machine, while mapping it and letting the page cache fault the bytes in
// on demand costs ~0.1 ms, because fontdb only touches the tables it parses.
// That was the whole 2.25x gap on `text_emojis` parse time (6.4 ms vs Rust's
// 2.8 ms).
//
// C++ deviation: Rust calls `memmap2::MmapOptions::map` and keeps the `Mmap`
// alive. The port has to do the same manually on both target platforms, so this
// is a small `MappedFile` RAII owner with `#if defined(_WIN32)` and a POSIX
// branch, and `nullptr` when mapping is not possible (empty file, permission
// error, unsupported platform). Callers fall back to reading the file.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace fontdb {

/// A read-only view of a whole file. Owns the mapping (or, when mapping is not
/// possible, nothing at all; the caller then reads the file into a vector).
class MappedFile {
public:
    MappedFile() = default;
    ~MappedFile();

    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;
    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;

    /// Port of `MmapOptions::new().map(&file)`. Returns `nullopt` when the file
    /// cannot be mapped; an empty file also returns `nullopt` (mapping zero
    /// bytes is not portable and the callers treat empty data as a bad font).
    static std::optional<MappedFile> open(const std::filesystem::path& path);

    const uint8_t* data() const { return data_; }
    size_t size() const { return size_; }

private:
    void unmap();

    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
#if defined(_WIN32)
    void* file_handle_ = nullptr;   // HANDLE
    void* mapping_handle_ = nullptr; // HANDLE
#endif
};

/// The bytes of a face, either mapped or read into memory.
///
/// Rust gets this for free: `Source::File` is mapped and `Source::Binary` is an
/// `Arc<Vec<u8>>`. The port has both shapes and wants `parse_face_info` to see
/// one plain byte range, so this holds whichever applies and exposes `data()`.
class FaceData {
public:
    FaceData() = default;

    /// Read the whole file into memory (the old behaviour, used when mapping
    /// fails or is unavailable).
    static FaceData from_file(const std::filesystem::path& path);
    static FaceData from_bytes(std::shared_ptr<const std::vector<uint8_t>> data);

    const uint8_t* data() const { return bytes_ ? bytes_->data() : mapped_.data(); }
    size_t size() const { return bytes_ ? bytes_->size() : mapped_.size(); }
    bool empty() const { return size() == 0; }
    explicit operator bool() const { return !empty(); }

private:
    std::shared_ptr<const std::vector<uint8_t>> bytes_;
    MappedFile mapped_;
};

} // namespace fontdb
