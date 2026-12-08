// Port of harfrust-0.16.1/src/ot/lookup/mod.rs (the byte-level helpers).
//
// The layout tables are full of big-endian integers whose width varies at run
// time (2 or 3 bytes for offsets, 2 or 4 for values), and the hot paths fix the
// width at compile time. Both forms live here, exactly as upstream.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace harfrust::ot {

/// Port of `read_be::<W>`: the big-endian unsigned integer of `W` bytes at
/// `pos`, or `nullopt` when it is out of bounds.
template <size_t W>
inline std::optional<uint32_t> read_be(std::span<const uint8_t> bytes, size_t pos) {
    if (pos > bytes.size() || W > bytes.size() - pos) return std::nullopt;
    if constexpr (W == 2) {
        return uint32_t((uint32_t(bytes[pos]) << 8) | uint32_t(bytes[pos + 1]));
    } else if constexpr (W == 3) {
        return (uint32_t(bytes[pos]) << 16) | (uint32_t(bytes[pos + 1]) << 8) |
               uint32_t(bytes[pos + 2]);
    } else {
        return (uint32_t(bytes[pos]) << 24) | (uint32_t(bytes[pos + 1]) << 16) |
               (uint32_t(bytes[pos + 2]) << 8) | uint32_t(bytes[pos + 3]);
    }
}

/// Port of `read_uint`: the unsigned integer of `width` bytes at `pos`, which
/// the caller has checked is in bounds.
inline uint32_t read_uint(std::span<const uint8_t> bytes, size_t pos, size_t width) {
    uint32_t value = 0;
    for (size_t i = 0; i < width; ++i) value = (value << 8) | uint32_t(bytes[pos + i]);
    return value;
}

/// Port of `be_uint`: a big-endian unsigned integer of two to four bytes.
inline uint32_t be_uint(std::span<const uint8_t> bytes) {
    switch (bytes.size()) {
        case 2: return (uint32_t(bytes[0]) << 8) | uint32_t(bytes[1]);
        case 3: return (uint32_t(bytes[0]) << 16) | (uint32_t(bytes[1]) << 8) | uint32_t(bytes[2]);
        case 4:
            return (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) |
                   (uint32_t(bytes[2]) << 8) | uint32_t(bytes[3]);
        default: return 0;
    }
}

/// Port of `Uints`: a run of `width`-byte big-endian integers read in place.
class Uints {
public:
    /// Port of `Uints::new`: the integers of `width` bytes in `range` of
    /// `data`, or `nullopt` when the range is out of bounds.
    static std::optional<Uints> new_(std::span<const uint8_t> data, size_t start, size_t end,
                                     size_t width) {
        if (width == 0 || start > end || end > data.size()) return std::nullopt;
        const size_t count = (end - start) / width;
        Uints u;
        u.bytes_ = data.subspan(start, count * width);
        u.len_ = static_cast<uint32_t>(count);
        u.width_ = static_cast<uint8_t>(width);
        return u;
    }

    /// Port of `Uints::at`: `count` integers of `width` bytes at `start`.
    static std::optional<Uints> at(std::span<const uint8_t> data, size_t start, size_t count,
                                   size_t width) {
        if (width != 0 && count > SIZE_MAX / width) return std::nullopt;
        const size_t bytes_len = count * width;
        if (start > data.size() || bytes_len > data.size() - start) return std::nullopt;
        Uints u;
        u.bytes_ = data.subspan(start, bytes_len);
        u.len_ = static_cast<uint32_t>(count);
        u.width_ = static_cast<uint8_t>(width);
        return u;
    }

    [[nodiscard]] size_t len() const { return len_; }
    [[nodiscard]] bool is_empty() const { return len_ == 0; }

    /// Port of `Uints::get`, which branches between the only two widths used
    /// (2 and 3 bytes); indices are at most 24 bits, so no product overflows.
    [[nodiscard]] std::optional<uint32_t> get(size_t index) const {
        if (index >= len_) return std::nullopt;
        // The layout tables use 2- and 3-byte offsets, but a GSUB/GPOS
        // extension subtable states a 4-byte offset and the port reads it
        // through this same helper. Falling back to `read_be<2>` for width 4
        // silently read the high half of the offset (so an extension's inner
        // table looked like it started at 0 or 1).
        switch (width_) {
            case 2: return read_be<2>(bytes_, index * 2);
            case 3: return read_be<3>(bytes_, index * 3);
            case 4: return read_be<4>(bytes_, index * 4);
            default: return std::nullopt;
        }
    }

    /// Port of `Uints::first`.
    [[nodiscard]] std::optional<uint32_t> first() const { return get(0); }

    /// Default construction is an empty run, which Rust gets from `Default`.
    Uints() = default;

private:
    std::span<const uint8_t> bytes_{};
    uint32_t len_ = 0;
    uint8_t width_ = 0;
};

} // namespace harfrust::ot
