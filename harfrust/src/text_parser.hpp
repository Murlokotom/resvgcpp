// Port of harfrust-0.16.1/src/text_parser.rs
//
// A byte cursor over a `&str`, used by the feature-syntax parser.

#pragma once

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

#include "tag.hpp"

namespace harfrust {

class TextParser {public:
    explicit TextParser(std::string_view text) : text_(text) {}

    [[nodiscard]] bool at_end() const { return pos_ >= text_.size(); }

    [[nodiscard]] std::optional<uint8_t> curr_byte() const {
        if (at_end()) return std::nullopt;
        return curr_byte_unchecked();
    }

    void advance(size_t n) { pos_ += n; }

    std::optional<bool> consume_byte(uint8_t c) {
        const auto curr = curr_byte();
        if (!curr || *curr != c) return std::nullopt;
        advance(1);
        return true;
    }

    void skip_spaces() {
        while (!at_end() && is_ascii_whitespace(curr_byte_unchecked())) advance(1);
    }

    std::optional<uint8_t> consume_quote() {
        const auto c = curr_byte();
        if (!c) return std::nullopt;
        if (*c == '\'' || *c == '"') {
            advance(1);
            return c;
        }
        return std::nullopt;
    }

    template <typename F>
    std::string_view consume_bytes(F&& f) {
        const size_t start = pos_;
        skip_bytes(f);
        return text_.substr(start, pos_ - start);
    }

    template <typename F>
    void skip_bytes(F&& f) {
        while (!at_end() && f(curr_byte_unchecked())) advance(1);
    }

    std::optional<Tag> consume_tag() {
        const std::string_view tag =
            consume_bytes([](uint8_t c) { return is_ascii_alphanumeric(c) || c == '_'; });
        if (tag.size() > 4) return std::nullopt;
        return tag_from_bytes_lossy(tag);
    }

    std::optional<int32_t> consume_i32() {
        const size_t start = pos_;

        if (const auto c = curr_byte(); c && (*c == '-' || *c == '+')) advance(1);

        skip_bytes([](uint8_t c) { return c >= '0' && c <= '9'; });

        const std::string_view slice = text_.substr(start, pos_ - start);
        if (slice.empty()) return std::nullopt;

        // Port of `slice.parse::<i32>().ok()`: the whole slice must parse.
        int64_t value = 0;
        size_t i = 0;
        bool negative = false;
        if (slice[0] == '-') {
            negative = true;
            i = 1;
        } else if (slice[0] == '+') {
            i = 1;
        }
        if (i >= slice.size()) return std::nullopt;
        for (; i < slice.size(); ++i) {
            const char c = slice[i];
            if (c < '0' || c > '9') return std::nullopt;
            value = value * 10 + (c - '0');
            if (value > 2147483648LL) return std::nullopt;
        }
        if (negative) {
            value = -value;
            if (value < -2147483648LL) return std::nullopt;
        } else if (value > 2147483647LL) {
            return std::nullopt;
        }
        return static_cast<int32_t>(value);
    }

    std::optional<float> consume_f32() {
        const size_t start = pos_;

        if (const auto c = curr_byte(); c && (*c == '-' || *c == '+')) advance(1);

        skip_bytes([](uint8_t c) { return c >= '0' && c <= '9'; });

        if (consume_byte('.') && true) {
            skip_bytes([](uint8_t c) { return c >= '0' && c <= '9'; });
        }

        const std::string_view slice = text_.substr(start, pos_ - start);
        if (slice.empty()) return std::nullopt;

        // Port of `slice.parse::<f32>().ok()`.
        std::string buffer(slice);
        char* end = nullptr;
        const float value = std::strtof(buffer.c_str(), &end);
        if (end != buffer.c_str() + buffer.size()) return std::nullopt;
        return value;
    }

    std::optional<bool> consume_bool() {
        skip_spaces();

        const std::string_view value = consume_bytes([](uint8_t c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        });

        if (value.size() == 2) {
            if (eq_ignore_ascii_case(value[0], 'o') && eq_ignore_ascii_case(value[1], 'n')) {
                return true;
            }
        } else if (value.size() == 3) {
            if (eq_ignore_ascii_case(value[0], 'o') && eq_ignore_ascii_case(value[1], 'f') &&
                eq_ignore_ascii_case(value[2], 'f')) {
                return false;
            }
        }
        return std::nullopt;
    }

private:
    [[nodiscard]] uint8_t curr_byte_unchecked() const {
        return static_cast<uint8_t>(text_[pos_]);
    }

    static bool is_ascii_whitespace(uint8_t c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0B' || c == '\x0C';
    }

    static bool is_ascii_alphanumeric(uint8_t c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }

    static bool eq_ignore_ascii_case(char a, char b) {
        const auto lower = [](char c) {
            return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        };
        return lower(a) == lower(b);
    }

    size_t pos_ = 0;
    std::string_view text_;
};

} // namespace harfrust
