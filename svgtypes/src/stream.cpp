// Port of svgtypes/src/stream.rs

#include "stream.hpp"
#include <algorithm>
#include <cstring>

namespace svgtypes {

static inline bool is_non_ascii_ident(uint32_t cp) {
    return cp == 0xB7 ||
        (cp >= 0xC0 && cp <= 0xD6) ||
        (cp >= 0xD8 && cp <= 0xF6) ||
        (cp >= 0xF8 && cp <= 0x37D) ||
        (cp >= 0x37F && cp <= 0x1FFF) ||
        cp == 0x200C || cp == 0x200D ||
        cp == 0x203F || cp == 0x2040 ||
        (cp >= 0x2070 && cp <= 0x218F) ||
        (cp >= 0x2C00 && cp <= 0x2FEF) ||
        (cp >= 0x3001 && cp <= 0xD7FF) ||
        (cp >= 0xF900 && cp <= 0xFDCF) ||
        (cp >= 0xFDF0 && cp <= 0xFFFD) ||
        cp >= 0x10000;
}

static inline bool is_escape(uint32_t) {
    // TODO: this
    return false;
}

static inline bool is_name_start(uint32_t cp) {
    if (cp == '_' || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z')) return true;
    return is_non_ascii_ident(cp) || is_escape(cp);
}

static inline bool is_name_char(uint32_t cp) {
    if (cp == '_' || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') || cp == '-') return true;
    return is_non_ascii_ident(cp) || is_escape(cp);
}

// Decode one UTF-8 codepoint at p (p < end). Returns {codepoint, bytes_consumed}. Invalid -> {0xFFFD,1}.
static inline std::pair<uint32_t,size_t> utf8_next(const char* p, const char* end) {
    if (p >= end) return {0,0};
    unsigned char c = (unsigned char)*p;
    if (c < 0x80) return {c,1};
    if ((c >> 5) == 0x6 && p+1 < end) {
        unsigned char c1 = (unsigned char)p[1];
        if ((c1 & 0xC0) == 0x80) return {((uint32_t)(c & 0x1F) << 6) | (c1 & 0x3F), 2};
    } else if ((c >> 4) == 0xE && p+2 < end) {
        unsigned char c1=(unsigned char)p[1], c2=(unsigned char)p[2];
        if ((c1&0xC0)==0x80 && (c2&0xC0)==0x80) return {((uint32_t)(c&0x0F)<<12)|((uint32_t)(c1&0x3F)<<6)|(c2&0x3F),3};
    } else if ((c >> 3) == 0x1E && p+3 < end) {
        unsigned char c1=(unsigned char)p[1],c2=(unsigned char)p[2],c3=(unsigned char)p[3];
        if ((c1&0xC0)==0x80&&(c2&0xC0)==0x80&&(c3&0xC0)==0x80)
            return {((uint32_t)(c&0x07)<<18)|((uint32_t)(c1&0x3F)<<12)|((uint32_t)(c2&0x3F)<<6)|(c3&0x3F),4};
    }
    return {0xFFFD,1};
}

size_t Stream::calc_char_pos() const { return calc_char_pos_at(pos_); }

size_t Stream::calc_char_pos_at(size_t byte_pos) const {
    size_t pos = 1;
    const char* p = text.data();
    const char* end = p + text.size();
    size_t idx = 0;
    while (p < end && idx < byte_pos) {
        auto [cp, n] = utf8_next(p, end);
        (void)cp;
        p += n; idx += n;
        if (idx > byte_pos) break;
        pos += 1;
    }
    return pos;
}

Result<uint8_t> Stream::curr_byte() const {
    if (at_end()) return Error::UnexpectedEndOfStream();
    return curr_byte_unchecked();
}

Result<uint8_t> Stream::next_byte() const {
    if (pos_ + 1 >= text.size()) return Error::UnexpectedEndOfStream();
    return (uint8_t)text[pos_ + 1];
}

void Stream::advance(size_t n) {
    pos_ += n;
}

void Stream::skip_spaces() {
    while (!at_end() && ByteExt::is_space(curr_byte_unchecked())) advance(1);
}

bool Stream::starts_with(std::string_view s) const {
    if (pos_ + s.size() > text.size()) return false;
    return text.substr(pos_, s.size()) == s;
}

Result<void> Stream::consume_byte(uint8_t c) {
    auto b = curr_byte();
    if (b.is_err()) return b.unwrap_err();
    if (b.unwrap() != c) {
        return Error::InvalidChar({curr_byte_unchecked(), c}, calc_char_pos());
    }
    advance(1);
    return Result<void>();
}

Result<std::string_view> Stream::parse_ident() {
    size_t start = pos();

    if (!at_end() && curr_byte_unchecked() == '-') {
        advance(1);
    }

    const char* p = text.data() + pos_;
    const char* end = text.data() + text.size();
    bool first = true;
    while (p < end) {
        auto [cp, n] = utf8_next(p, end);
        if (first) {
            if (is_name_start(cp)) { p += n; pos_ += n; first = false; }
            else return Error::InvalidIdent();
        } else {
            if (is_name_char(cp)) { p += n; pos_ += n; }
            else break;
        }
    }

    if (start == pos()) return Error::InvalidIdent();
    return slice_back(start);
}

std::string_view Stream::consume_ascii_ident() {
    size_t start = pos_;
    skip_bytes([](const Stream&, uint8_t c){ return ByteExt::is_ascii_ident(c); });
    return slice_back(start);
}

Result<std::string_view> Stream::parse_quoted_string() {
    auto qb = curr_byte();
    if (qb.is_err()) return qb.unwrap_err();
    uint8_t quote = qb.unwrap();
    if (quote != '\'' && quote != '"') return Error::InvalidValue();

    uint8_t prev = quote;
    advance(1);
    size_t start = pos();

    while (!at_end()) {
        uint8_t curr = curr_byte_unchecked();
        if (curr == quote) {
            if (prev != '\\') break;
        }
        prev = curr;
        advance(1);
    }

    auto value = slice_back(start);
    auto cb = consume_byte(quote);
    if (cb.is_err()) return cb.unwrap_err();
    return value;
}

Result<void> Stream::consume_string(std::string_view s) {
    if (at_end()) return Error::UnexpectedEndOfStream();
    if (!starts_with(s)) {
        size_t len = std::min(s.size(), text.size() - pos_);
        // collect chars, do not slice on char boundary
        std::string actual;
        const char* p = text.data() + pos_;
        const char* end = text.data() + text.size();
        size_t taken = 0;
        while (p < end && taken < len) {
            auto [cp, n] = utf8_next(p, end);
            actual.append(p, n);
            p += n; taken += n;
        }
        return Error::InvalidString({actual, std::string(s)}, calc_char_pos());
    }
    advance(s.size());
    return Result<void>();
}

Result<double> Stream::parse_number_or_percent() {
    skip_spaces();
    auto n = parse_number();
    if (n.is_err()) return n.unwrap_err();
    if (starts_with("%")) {
        advance(1);
        return n.unwrap() / 100.0;
    }
    return n.unwrap();
}

Result<double> Stream::parse_list_number_or_percent() {
    if (at_end()) return Error::UnexpectedEndOfStream();
    auto l = parse_number_or_percent();
    if (l.is_err()) return l.unwrap_err();
    skip_spaces();
    parse_list_separator();
    return l.unwrap();
}

void Stream::skip_digits() {
    skip_bytes([](const Stream&, uint8_t c){ return ByteExt::is_digit(c); });
}

void Stream::parse_list_separator() {
    if (is_curr_byte_eq(',')) advance(1);
}

} // namespace svgtypes