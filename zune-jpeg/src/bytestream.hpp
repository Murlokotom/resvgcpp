// Port of the in-memory parts of zune-core-0.5.1's bytestream reader
// (`ZCursor` + the `ZByteReaderTrait` methods zune-jpeg calls).
//
// The Rust decoder is generic over `T: ZByteReaderTrait`; `usvg`/`resvg` always
// pass a `ZCursor` over an in-memory `&[u8]`, so the port only models that case.
#pragma once

#include <cstddef>
#include <cstdint>

namespace zune_core {

/// Port of `ZCursor::read_byte_no_error_impl`: reads past the end as 0 and
/// always advances.
class ZCursor {
public:
    ZCursor() = default;
    explicit ZCursor(const uint8_t* data, size_t len) : data_(data), len_(len) {}

    /// Reads one byte, returning 0 past the end, and always advances.
    uint8_t read_byte_no_error() {
        const uint8_t b = position_ < len_ ? data_[position_] : 0;
        ++position_;
        return b;
    }

    /// Port of `read_const_bytes_impl::<N>`: all-or-nothing, and does not move on
    /// failure.
    bool read_const_bytes(const uint8_t** out, size_t n) {
        if (position_ + n <= len_) {
            *out = data_ + position_;
            position_ += n;
            return true;
        }
        return false;
    }

    /// Port of `rewind`: saturates at zero.
    void rewind(size_t num) { position_ = position_ >= num ? position_ - num : 0; }

    /// Port of `skip`: wrapping add (may point past the buffer).
    void skip(size_t num) { position_ += num; }

    /// Port of `is_eof_impl`.
    bool eof() const { return position_ >= len_; }

    /// Port of `z_position_impl`.
    size_t position() const { return position_; }

    /// Port of `z_seek_impl(ZSeekFrom::Start)`.
    void seek_start(size_t n) { position_ = n; }

private:
    const uint8_t* data_ = nullptr;
    size_t len_ = 0;
    size_t position_ = 0;
};

} // namespace zune_core
