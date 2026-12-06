// Port of read-fonts-0.47.0/src/font_data.rs (the subset the text stack needs).
//
// `FontData` is a byte slice with bounds-checked big-endian reads; every
// accessor returns `false`/`nullopt` where Rust returns
// `Err(ReadError::OutOfBounds)`. A table that fails to parse is reported as a
// missing table by the callers, which is exactly what Rust's generated
// `read` implementations do for the fixed-size tables.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace read_fonts {

class FontData {
public:
    FontData() = default;
    explicit FontData(std::span<const uint8_t> bytes) : bytes_(bytes) {}

    std::span<const uint8_t> bytes() const { return bytes_; }
    size_t len() const { return bytes_.size(); }
    bool is_empty() const { return bytes_.empty(); }

    /// Port of `FontData::slice`.
    std::optional<FontData> slice(size_t start, size_t end) const {
        if (start > bytes_.size() || end > bytes_.size() || end < start) return std::nullopt;
        return FontData(bytes_.subspan(start, end - start));
    }

    /// Port of `FontData::split_off`.
    std::optional<FontData> split_off(size_t pos) const {
        if (pos > bytes_.size()) return std::nullopt;
        return FontData(bytes_.subspan(pos));
    }

    /// Port of `FontData::read_at::<u8>`.
    std::optional<uint8_t> read_u8(size_t offset) const {
        if (offset >= bytes_.size()) return std::nullopt;
        return bytes_[offset];
    }

    /// Port of `FontData::read_at::<u16>`.
    std::optional<uint16_t> read_u16(size_t offset) const {
        if (offset > bytes_.size() || bytes_.size() - offset < 2) return std::nullopt;
        return uint16_t((uint16_t(bytes_[offset]) << 8) | bytes_[offset + 1]);
    }

    /// Port of `FontData::read_at::<i16>`.
    std::optional<int16_t> read_i16(size_t offset) const {
        auto v = read_u16(offset);
        if (!v) return std::nullopt;
        return int16_t(*v);
    }

    /// Port of `FontData::read_at::<u32>`.
    std::optional<uint32_t> read_u32(size_t offset) const {
        if (offset > bytes_.size() || bytes_.size() - offset < 4) return std::nullopt;
        const uint8_t* p = bytes_.data() + offset;
        return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) |
               uint32_t(p[3]);
    }

    /// Port of `FontData::read_at::<i32>`.
    std::optional<int32_t> read_i32(size_t offset) const {
        auto v = read_u32(offset);
        if (!v) return std::nullopt;
        return int32_t(*v);
    }

private:
    std::span<const uint8_t> bytes_;
};

/// Big-endian scalar reads over a raw slice, used by the table views that hold
/// a `FontData` like their Rust counterparts.
inline std::optional<uint16_t> be_u16(std::span<const uint8_t> d, size_t off) {
    if (off > d.size() || d.size() - off < 2) return std::nullopt;
    return uint16_t((uint16_t(d[off]) << 8) | d[off + 1]);
}

inline std::optional<int16_t> be_i16(std::span<const uint8_t> d, size_t off) {
    auto v = be_u16(d, off);
    if (!v) return std::nullopt;
    return int16_t(*v);
}

inline std::optional<uint32_t> be_u32(std::span<const uint8_t> d, size_t off) {
    if (off > d.size() || d.size() - off < 4) return std::nullopt;
    const uint8_t* p = d.data() + off;
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) |
           uint32_t(p[3]);
}

inline std::optional<int32_t> be_i32(std::span<const uint8_t> d, size_t off) {
    auto v = be_u32(d, off);
    if (!v) return std::nullopt;
    return int32_t(*v);
}

} // namespace read_fonts
