// Port of simplecss/src/stream.rs

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace simplecss {

// Port of stream.rs `CssCharExt` for a code point.
inline bool css_is_name_start(uint32_t c) {
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c > 237;
}

inline bool css_is_name_char(uint32_t c) {
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c > 237;
}

// Port of `str::trim()` for the CSS whitespace set Rust trims (Unicode
// whitespace); the parser only ever feeds it ASCII-ish slices, so ASCII is
// enough here and is what the corpus exercises.
inline std::string_view trim_spaces(std::string_view s) {
    auto is_ws = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
               c == '\x0B' || c == '\x0C';
    };
    while (!s.empty() && is_ws(s.front())) s.remove_prefix(1);
    while (!s.empty() && is_ws(s.back())) s.remove_suffix(1);
    return s;
}

// Port of `u8::saturating_add`.
inline uint8_t saturating_add_u8(uint8_t a, uint8_t b) {
    unsigned sum = static_cast<unsigned>(a) + static_cast<unsigned>(b);
    return static_cast<uint8_t>(sum > 255u ? 255u : sum);
}

// Decodes one UTF-8 code point at `i`, advancing `i` by its length.
// Invalid sequences yield the replacement code point 0xFFFD and consume 1 byte,
// which cannot be a name start/char, matching Rust's behaviour of never seeing
// such a byte as `is_name_start`.
inline uint32_t css_next_char(std::string_view s, size_t& i) {
    if (i >= s.size()) return 0;
    auto b0 = static_cast<uint8_t>(s[i]);
    size_t len = 1;
    uint32_t cp = b0;
    if (b0 >= 0xF0 && b0 <= 0xF4) { len = 4; cp = b0 & 0x07u; }
    else if (b0 >= 0xE0) { len = 3; cp = b0 & 0x0Fu; }
    else if (b0 >= 0xC0) { len = 2; cp = b0 & 0x1Fu; }
    else { i += 1; return b0; }

    if (i + len > s.size()) { i = s.size(); return 0xFFFD; }
    for (size_t k = 1; k < len; ++k) {
        auto b = static_cast<uint8_t>(s[i + k]);
        if ((b & 0xC0) != 0x80) { i += 1; return 0xFFFD; }
        cp = (cp << 6) | (b & 0x3Fu);
    }
    i += len;
    return cp;
}

// Port of stream.rs Stream.
struct Stream {
    std::string_view text;
    size_t pos = 0;
    size_t end = 0;

    explicit Stream(std::string_view t = "") : text(t), pos(0), end(t.size()) {}

    size_t position() const { return pos; }
    void jump_to_end() { pos = end; }
    bool at_end() const { return pos >= end; }

    // Rust returns `Result<u8, Error>`; `nullopt` stands for the error.
    std::optional<uint8_t> curr_byte() const {
        if (at_end()) return std::nullopt;
        return curr_byte_unchecked();
    }

    uint8_t curr_byte_unchecked() const { return static_cast<uint8_t>(text[pos]); }

    std::optional<uint8_t> next_byte() const {
        if (pos + 1 >= end) return std::nullopt;
        return static_cast<uint8_t>(text[pos + 1]);
    }

    void advance(size_t n = 1) { pos += n; }

    bool consume_byte(uint8_t c) {
        auto curr = curr_byte();
        if (!curr || *curr != c) return false;
        advance(1);
        return true;
    }

    void try_consume_byte(uint8_t c) {
        auto curr = curr_byte();
        if (curr && *curr == c) advance(1);
    }

    template <typename F>
    std::string_view consume_bytes(F f) {
        size_t start = pos;
        skip_bytes(f);
        return slice_back(start);
    }

    template <typename F>
    void skip_bytes(F f) {
        while (!at_end() && f(curr_byte_unchecked())) advance(1);
    }

    std::string_view slice_range(size_t start, size_t stop) const {
        return text.substr(start, stop - start);
    }

    std::string_view slice_back(size_t start) const { return text.substr(start, pos - start); }

    std::string_view slice_tail() const { return text.substr(pos); }

    void skip_spaces() {
        while (!at_end()) {
            switch (curr_byte_unchecked()) {
                case ' ': case '\t': case '\n': case '\r': case '\x0C':
                    advance(1);
                    break;
                default:
                    goto done;
            }
        }
    done:;
    }

    bool skip_spaces_and_comments() {
        skip_spaces();
        while (curr_byte() == std::optional<uint8_t>('/') &&
               next_byte() == std::optional<uint8_t>('*')) {
            if (!skip_comment()) return false;
            skip_spaces();
        }
        return true;
    }

    std::optional<std::string_view> consume_ident() {
        size_t start = position();

        if (curr_byte() == std::optional<uint8_t>('-')) advance(1);

        size_t i = pos;
        uint32_t c = css_next_char(text.substr(0, end), i);
        if (i > pos) {
            if (css_is_name_start(c)) {
                advance(i - pos);
            } else {
                return std::nullopt;
            }
        }

        for (;;) {
            size_t j = pos;
            uint32_t n = css_next_char(text.substr(0, end), j);
            if (j > pos && css_is_name_char(n)) {
                advance(j - pos);
            } else {
                break;
            }
        }

        if (start == pos) return std::nullopt;

        return slice_back(start);
    }

    std::optional<std::string_view> consume_string() {
        auto quote = curr_byte();
        if (!quote) return std::nullopt;
        if (*quote == '\'' || *quote == '"') {
            uint8_t prev = *quote;
            advance(1);

            size_t start = pos;

            while (!at_end()) {
                uint8_t curr = curr_byte_unchecked();

                if (curr == *quote && prev != '\\') break;

                prev = curr;
                advance(1);
            }

            std::string_view value = slice_back(start);

            // Check for closing quote.
            if (!consume_byte(*quote)) return std::nullopt;

            return value;
        }

        return consume_ident();
    }

    bool skip_comment() { return skip_comment_impl(); }

private:
    bool skip_comment_impl() {
        if (!consume_byte('/')) return false;
        if (!consume_byte('*')) return false;

        while (!at_end()) {
            uint8_t curr = curr_byte_unchecked();
            if (curr == '*' && next_byte() == std::optional<uint8_t>('/')) break;
            advance(1);
        }

        if (!consume_byte('*')) return false;
        if (!consume_byte('/')) return false;
        return true;
    }
};

} // namespace simplecss
