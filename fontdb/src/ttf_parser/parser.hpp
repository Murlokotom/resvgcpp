// Port of fontdb-0.24.0/src/ttf_parser/parser.rs
//
// A minimal, inlined subset of ttf-parser's binary parsing utilities. Kept as a
// separate translation unit so the 1:1 file mapping to fontdb is preserved.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace fontdb::ttf_parser {

/// Port of `ttf_parser::parser::Stream`.
class Stream {
public:
    Stream(std::span<const uint8_t> data, size_t offset = 0) : data_(data), offset_(offset) {}

    size_t offset() const { return offset_; }
    std::span<const uint8_t> data() const { return data_; }

    /// Port of `Stream::tail`.
    std::optional<std::span<const uint8_t>> tail() const {
        if (offset_ > data_.size()) return std::nullopt;
        return data_.subspan(offset_);
    }

    /// Port of `Stream::advance` (unchecked).
    void advance(size_t len) { offset_ += len; }

    /// Port of `Stream::advance_checked`.
    bool advance_checked(size_t len) {
        if (offset_ + len <= data_.size()) {
            advance(len);
            return true;
        }
        return false;
    }

    /// Port of `Stream::read_bytes`.
    std::optional<std::span<const uint8_t>> read_bytes(size_t len) {
        if (offset_ > data_.size() || len > data_.size() - offset_) return std::nullopt;
        auto v = data_.subspan(offset_, len);
        advance(len);
        return v;
    }

    /// Port of `Stream::read::<u16>`.
    std::optional<uint16_t> read_u16() {
        auto v = read_bytes(2);
        if (!v) return std::nullopt;
        return uint16_t(((*v)[0] << 8) | (*v)[1]);
    }

    /// Port of `Stream::read::<u32>`.
    std::optional<uint32_t> read_u32() {
        auto v = read_bytes(4);
        if (!v) return std::nullopt;
        const auto& d = *v;
        return (uint32_t(d[0]) << 24) | (uint32_t(d[1]) << 16) | (uint32_t(d[2]) << 8) |
               uint32_t(d[3]);
    }

    /// Port of `Stream::read_at::<u16>`.
    static std::optional<uint16_t> read_at_u16(std::span<const uint8_t> data, size_t offset) {
        if (offset > data.size() || data.size() - offset < 2) return std::nullopt;
        return uint16_t((data[offset] << 8) | data[offset + 1]);
    }

    /// Port of `Stream::read_at::<i16>`.
    static std::optional<int16_t> read_at_i16(std::span<const uint8_t> data, size_t offset) {
        auto v = read_at_u16(data, offset);
        if (!v) return std::nullopt;
        return int16_t(*v);
    }

private:
    std::span<const uint8_t> data_;
    size_t offset_ = 0;
};

/// Port of `ttf_parser::Tag` (a 4-byte big-endian tag).
struct Tag {
    uint32_t value = 0;

    static constexpr Tag from_bytes(const char (&b)[5]) {
        return Tag{(uint32_t(uint8_t(b[0])) << 24) | (uint32_t(uint8_t(b[1])) << 16) |
                   (uint32_t(uint8_t(b[2])) << 8) | uint32_t(uint8_t(b[3]))};
    }

    bool operator==(const Tag& o) const = default;
    bool operator<(const Tag& o) const { return value < o.value; }
    bool operator>(const Tag& o) const { return value > o.value; }
};

} // namespace fontdb::ttf_parser
