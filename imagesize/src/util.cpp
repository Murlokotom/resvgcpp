// Port of imagesize-0.15.0/src/util.rs

#include "util.hpp"

#include <cstring>
#include <utility>

namespace imagesize::util {

namespace {

// Port of Rust `std::str::from_utf8` validation for the byte sequences that
// `read_line_capped` / `read_null_terminated_string` accept.
bool is_valid_utf8(const uint8_t* s, size_t len) {
    size_t i = 0;
    while (i < len) {
        uint8_t c = s[i];
        if (c < 0x80) {
            ++i;
            continue;
        }
        size_t need;
        uint32_t cp;
        if ((c & 0xE0) == 0xC0) {
            need = 1;
            cp = c & 0x1F;
            if (cp < 2) return false; // overlong
        } else if ((c & 0xF0) == 0xE0) {
            need = 2;
            cp = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            need = 3;
            cp = c & 0x07;
        } else {
            return false;
        }
        if (i + need >= len) return false;
        for (size_t k = 1; k <= need; ++k) {
            uint8_t cc = s[i + k];
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (need == 2 && cp < 0x800) return false;
        if (need == 3 && cp < 0x10000) return false;
        if (cp > 0x10FFFF) return false;
        if (cp >= 0xD800 && cp <= 0xDFFF) return false;
        i += need + 1;
    }
    return true;
}

} // namespace

std::optional<uint64_t> read_u64(Reader& reader, Endian endianness) {
    uint8_t buf[8];
    if (!reader.read_exact(buf, 8)) return std::nullopt;
    uint64_t v = 0;
    if (endianness == Endian::Little) {
        for (int i = 7; i >= 0; --i) v = (v << 8) | buf[i];
    } else {
        for (int i = 0; i < 8; ++i) v = (v << 8) | buf[i];
    }
    return v;
}

std::optional<int32_t> read_i32(Reader& reader, Endian endianness) {
    uint8_t buf[4];
    if (!reader.read_exact(buf, 4)) return std::nullopt;
    uint32_t v;
    if (endianness == Endian::Little) {
        v = static_cast<uint32_t>(buf[0]) | (static_cast<uint32_t>(buf[1]) << 8) |
            (static_cast<uint32_t>(buf[2]) << 16) | (static_cast<uint32_t>(buf[3]) << 24);
    } else {
        v = (static_cast<uint32_t>(buf[0]) << 24) | (static_cast<uint32_t>(buf[1]) << 16) |
            (static_cast<uint32_t>(buf[2]) << 8) | static_cast<uint32_t>(buf[3]);
    }
    return static_cast<int32_t>(v);
}

std::optional<uint32_t> read_u32(Reader& reader, Endian endianness) {
    uint8_t buf[4];
    if (!reader.read_exact(buf, 4)) return std::nullopt;
    if (endianness == Endian::Little) {
        return static_cast<uint32_t>(buf[0]) | (static_cast<uint32_t>(buf[1]) << 8) |
               (static_cast<uint32_t>(buf[2]) << 16) | (static_cast<uint32_t>(buf[3]) << 24);
    }
    return (static_cast<uint32_t>(buf[0]) << 24) | (static_cast<uint32_t>(buf[1]) << 16) |
           (static_cast<uint32_t>(buf[2]) << 8) | static_cast<uint32_t>(buf[3]);
}

std::optional<uint32_t> read_u24(Reader& reader, Endian endianness) {
    uint8_t buf[3];
    if (!reader.read_exact(buf, 3)) return std::nullopt;
    if (endianness == Endian::Little) {
        return (static_cast<uint32_t>(buf[2]) << 16) | (static_cast<uint32_t>(buf[1]) << 8) |
               static_cast<uint32_t>(buf[0]);
    }
    return (static_cast<uint32_t>(buf[0]) << 16) | (static_cast<uint32_t>(buf[1]) << 8) |
           static_cast<uint32_t>(buf[2]);
}

std::optional<uint16_t> read_u16(Reader& reader, Endian endianness) {
    uint8_t buf[2];
    if (!reader.read_exact(buf, 2)) return std::nullopt;
    if (endianness == Endian::Little) {
        return static_cast<uint16_t>(static_cast<uint16_t>(buf[0]) |
                                     (static_cast<uint16_t>(buf[1]) << 8));
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(buf[0]) << 8) |
                                 static_cast<uint16_t>(buf[1]));
}

std::optional<uint8_t> read_u8(Reader& reader) {
    uint8_t buf[1];
    if (!reader.read_exact(buf, 1)) return std::nullopt;
    return buf[0];
}

std::optional<size_t> read_bits(uint128_t source, size_t num_bits, size_t offset,
                                size_t bits_size) {
    if (offset + num_bits < bits_size) {
        // `(source >> offset) as usize & ((1 << num_bits) - 1)`
        uint128_t mask = (static_cast<uint128_t>(1) << num_bits) - 1;
        return static_cast<size_t>((source >> offset) & mask);
    }
    return std::nullopt;
}

std::optional<std::pair<std::string, size_t>> read_tag(Reader& reader) {
    auto size = read_u32(reader, Endian::Big);
    if (!size) return std::nullopt;
    uint8_t tag_buf[4];
    if (!reader.read_exact(tag_buf, 4)) return std::nullopt;
    std::string tag(reinterpret_cast<const char*>(tag_buf), 4);
    return std::make_pair(std::move(tag), static_cast<size_t>(*size));
}

std::optional<std::vector<uint8_t>> read_until_capped(Reader& reader, uint8_t delimiter,
                                                      size_t max_size) {
    std::vector<uint8_t> bytes;
    size_t amount_read = 0;

    while (amount_read < max_size) {
        uint8_t byte;
        if (!reader.read_exact(&byte, 1)) return std::nullopt;
        if (byte == delimiter) break;
        bytes.push_back(byte);
        amount_read += 1;
    }

    if (amount_read >= max_size) return std::nullopt;
    return bytes;
}

std::optional<std::string> read_until_whitespace(Reader& reader, size_t max_size) {
    std::vector<uint8_t> bytes;
    size_t amount_read = 0;
    bool seen_non_whitespace = false;

    while (amount_read < max_size) {
        amount_read += 1;

        uint8_t byte;
        if (!reader.read_exact(&byte, 1)) return std::nullopt;

        bool is_ws = byte == ' ' || byte == '\t' || byte == '\n' || byte == '\r' ||
                     byte == 0x0C || byte == 0x0B;
        if (is_ws) {
            // If we've seen a non-whitespace character before then exit
            if (seen_non_whitespace) break;
            // Skip whitespace until we found first non-whitespace character
            continue;
        }

        bytes.push_back(byte);
        seen_non_whitespace = true;
    }

    if (amount_read >= max_size) return std::nullopt;
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

std::optional<std::string> read_line_capped(Reader& reader, size_t max_size) {
    auto bytes = read_until_capped(reader, '\n', max_size);
    if (!bytes) return std::nullopt;
    if (!is_valid_utf8(bytes->data(), bytes->size())) return std::nullopt;
    return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

std::optional<std::string> read_null_terminated_string(Reader& reader, size_t max_size) {
    auto bytes = read_until_capped(reader, 0, max_size);
    if (!bytes) return std::nullopt;
    if (!is_valid_utf8(bytes->data(), bytes->size())) return std::nullopt;
    return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

} // namespace imagesize::util
