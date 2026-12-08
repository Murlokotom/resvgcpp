// Port of harfrust-0.16.1/src/buffer.rs (the non-inline half).
//
// What shaping needs from the buffer: filling it with Unicode text, clearing
// and resetting it, growing the arrays under the same accounting, guessing the
// segment properties and reversing a run. The in-place glyph output mode that
// `ot/apply` drives is not here yet; it arrives with `ot/apply` itself, which
// is its only user.

#include "buffer.hpp"

#include <algorithm>
#include <iterator>

#include "unicode/mod.hpp"

namespace harfrust {

void Buffer::clear() {
    content_type_.reset();
    direction_ = Direction::Invalid;
    script_.reset();
    language_.reset();

    successful_ = true;
    have_positions_ = false;

    info_.clear();
    pos_.clear();
    len_ = 0;

    for (auto& row : context_) {
        for (auto& c : row) c = 0;
    }
    context_len_[0] = 0;
    context_len_[1] = 0;

    serial_ = 0;
    max_len_ = MAX_LEN_DEFAULT;
    max_ops_ = MAX_OPS_DEFAULT;
}

void Buffer::reset() {
    clear();
    flags_ = 0;
    cluster_level_ = 0;
    invisible_.reset();
    not_found_.reset();
    not_found_variation_selector_.reset();
}

bool Buffer::set_length(size_t len) {
    if (!ensure(len)) return false;
    if (len > len_) {
        for (size_t i = len_; i < len; ++i) info_[i] = GlyphInfo{};
        if (have_positions_) {
            for (size_t i = len_; i < len; ++i) pos_[i] = GlyphPosition{};
        }
    }
    len_ = len;
    return true;
}

bool Buffer::ensure(size_t size) {
    if (size <= info_.size()) return true;
    return enlarge(size);
}

bool Buffer::enlarge(size_t size) {
    if (size > max_len_) {
        successful_ = false;
        return false;
    }

    info_.resize(size, GlyphInfo{});
    pos_.resize(size, GlyphPosition{});
    return true;
}

void Buffer::push(uint32_t codepoint, uint32_t cluster) {
    content_type_ = ContentType::Unicode;
    if (!ensure(len_ + 1)) return;
    GlyphInfo& slot = info_[len_];
    slot = GlyphInfo{};
    slot.glyph_id = codepoint;
    slot.cluster = cluster;
    ++len_;
}

void Buffer::push_str(std::string_view text) {
    // Rust reserves exactly one slot per `char`, so count them first: a later
    // `ensure` then sees the same allocation size upstream would.
    size_t chars = 0;
    for (size_t i = 0; i < text.size();) {
        const uint8_t b = static_cast<uint8_t>(text[i]);
        if (b < 0x80) {
            i += 1;
        } else if ((b & 0xE0) == 0xC0) {
            i += 2;
        } else if ((b & 0xF0) == 0xE0) {
            i += 3;
        } else {
            i += 4;
        }
        ++chars;
    }
    if (!ensure(len_ + chars)) return;
    content_type_ = ContentType::Unicode;

    // `push_str` clusters by the UTF-8 byte offset of each character. Invalid
    // UTF-8 cannot reach here: the Rust API takes `&str`.
    size_t i = 0;
    while (i < text.size()) {
        const uint8_t b = static_cast<uint8_t>(text[i]);
        uint32_t cp = 0;
        size_t width = 1;
        if (b < 0x80) {
            cp = b;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < text.size()) {
            cp = ((b & 0x1Fu) << 6) | (static_cast<uint8_t>(text[i + 1]) & 0x3Fu);
            width = 2;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < text.size()) {
            cp = ((b & 0x0Fu) << 12) | ((static_cast<uint8_t>(text[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<uint8_t>(text[i + 2]) & 0x3Fu);
            width = 3;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < text.size()) {
            cp = ((b & 0x07u) << 18) | ((static_cast<uint8_t>(text[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<uint8_t>(text[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<uint8_t>(text[i + 3]) & 0x3Fu);
            width = 4;
        } else {
            // Not reachable through the Rust API, but stay defined rather than
            // reading past the end.
            cp = 0xFFFD;
        }

        GlyphInfo& slot = info_[len_];
        slot = GlyphInfo{};
        slot.glyph_id = cp;
        slot.cluster = static_cast<uint32_t>(i);
        ++len_;
        i += width;
    }
}

void Buffer::push_latin1(std::span<const uint8_t> bytes, uint32_t cluster_offset) {
    const size_t start = len_;
    const size_t end = start + bytes.size();
    if (end < start) return;  // `saturating_add` overflowed: nothing to do
    if (!ensure(end)) return;
    content_type_ = ContentType::Unicode;
    for (size_t i = 0; i < bytes.size(); ++i) {
        GlyphInfo& slot = info_[start + i];
        slot = GlyphInfo{};
        slot.glyph_id = bytes[i];
        slot.cluster = cluster_offset + static_cast<uint32_t>(i);
    }
    len_ = end;
}

void Buffer::push_utf16(std::span<const uint16_t> units, uint32_t cluster_offset) {
    if (units.empty()) return;

    bool has_surrogate = false;
    for (uint16_t u : units) {
        if (u >= 0xD800 && u <= 0xDFFF) {
            has_surrogate = true;
            break;
        }
    }
    if (!has_surrogate) {
        const size_t start = len_;
        const size_t end = start + units.size();
        if (end < start) return;
        if (!ensure(end)) return;
        content_type_ = ContentType::Unicode;
        for (size_t i = 0; i < units.size(); ++i) {
            GlyphInfo& slot = info_[start + i];
            slot = GlyphInfo{};
            slot.glyph_id = units[i];
            slot.cluster = cluster_offset + static_cast<uint32_t>(i);
        }
        len_ = end;
        return;
    }

    const size_t end = len_ + units.size();
    if (end < len_) return;
    if (!ensure(end)) return;
    content_type_ = ContentType::Unicode;

    // `char::decode_utf16`: a high surrogate followed by a low one forms one
    // character; a lone surrogate becomes U+FFFD and consumes one unit.
    uint32_t cluster = cluster_offset;
    size_t i = 0;
    while (i < units.size() && len_ < end) {
        const uint16_t unit = units[i];
        uint32_t cp;
        size_t consumed;
        size_t utf16_len;
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < units.size() && units[i + 1] >= 0xDC00 &&
            units[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((static_cast<uint32_t>(unit - 0xD800) << 10) |
                            static_cast<uint32_t>(units[i + 1] - 0xDC00));
            consumed = 2;
            utf16_len = 2;
        } else if (unit >= 0xD800 && unit <= 0xDFFF) {
            cp = 0xFFFD;
            consumed = 1;
            utf16_len = 1;
        } else {
            cp = unit;
            consumed = 1;
            utf16_len = 1;
        }

        GlyphInfo& slot = info_[len_];
        slot = GlyphInfo{};
        slot.glyph_id = cp;
        slot.cluster = cluster;
        ++len_;
        cluster += static_cast<uint32_t>(utf16_len);
        i += consumed;
    }
}

void Buffer::push_codepoints(std::span<const uint32_t> codepoints) {
    const size_t start = len_;
    const size_t end = start + codepoints.size();
    if (end < start) return;
    if (!ensure(end)) return;
    content_type_ = ContentType::Unicode;
    for (size_t i = 0; i < codepoints.size(); ++i) {
        GlyphInfo& slot = info_[start + i];
        slot = GlyphInfo{};
        slot.glyph_id = codepoints[i];
        slot.cluster = static_cast<uint32_t>(i);
    }
    len_ = end;
}

void Buffer::guess_segment_properties() {
    if (!script_.has_value()) {
        for (size_t i = 0; i < len_; ++i) {
            const Script s = unicode::script(as_codepoint(info_[i]));
            if (s == Script::COMMON || s == Script::INHERITED || s == Script::UNKNOWN) {
                continue;
            }
            script_ = s;
            break;
        }
    }

    if (direction_ == Direction::Invalid) {
        if (script_.has_value()) {
            if (auto d = direction_from_script(*script_)) direction_ = *d;
        }
        if (direction_ == Direction::Invalid) direction_ = Direction::LeftToRight;
    }

    // TODO upstream: language must be set.
}

void Buffer::reverse() {
    if (is_empty()) return;
    reverse_range(0, len_);
}

void Buffer::reverse_range(size_t start, size_t end) {
    if (end - start < 2) return;
    if (end > info_.size()) end = info_.size();
    if (start >= end) return;

    std::reverse(info_.begin() + static_cast<ptrdiff_t>(start),
                 info_.begin() + static_cast<ptrdiff_t>(end));
    if (have_positions_) {
        std::reverse(pos_.begin() + static_cast<ptrdiff_t>(start),
                     pos_.begin() + static_cast<ptrdiff_t>(end));
    }
}

} // namespace harfrust
