// Port of svgtypes/src/stream.rs

#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <optional>
#include "error.hpp"
#include "length.hpp"
#include "angle.hpp"
#include "color.hpp"
#include "directional_position.hpp"
#include "font.hpp"

namespace svgtypes {

struct ByteExt {
    static inline bool is_sign(uint8_t c) { return c == '+' || c == '-'; }
    static inline bool is_digit(uint8_t c) { return c >= '0' && c <= '9'; }
    static inline bool is_hex_digit(uint8_t c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); }
    static inline bool is_space(uint8_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
    static inline bool is_ascii_ident(uint8_t c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_';
    }
};

struct Stream {
    std::string_view text;
    size_t pos_ = 0;

    Stream() = default;
    explicit Stream(std::string_view t) : text(t), pos_(0) {}

    size_t pos() const { return pos_; }
    size_t calc_char_pos() const;
    size_t calc_char_pos_at(size_t byte_pos) const;
    void jump_to_end() { pos_ = text.size(); }
    bool at_end() const { return pos_ >= text.size(); }

    Result<uint8_t> curr_byte() const;
    uint8_t curr_byte_unchecked() const { return (uint8_t)text[pos_]; }
    bool is_curr_byte_eq(uint8_t c) const { return !at_end() && curr_byte_unchecked() == c; }
    Result<uint8_t> next_byte() const;

    void advance(size_t n);
    void skip_spaces();
    bool starts_with(std::string_view s) const;

    Result<void> consume_byte(uint8_t c);
    Result<std::string_view> parse_ident();
    std::string_view consume_ascii_ident();
    Result<std::string_view> parse_quoted_string();
    Result<void> consume_string(std::string_view s);

    template<typename F>
    std::string_view consume_bytes(F&& f) {
        size_t start = pos();
        skip_bytes(std::forward<F>(f));
        return slice_back(start);
    }
    template<typename F>
    void skip_bytes(F&& f) {
        while (!at_end()) {
            uint8_t c = curr_byte_unchecked();
            if (f(*this, c)) advance(1);
            else break;
        }
    }

    std::string_view slice_back(size_t start) const { return text.substr(start, pos_ - start); }
    std::string_view slice_tail() const { return text.substr(pos_); }

    // number.rs
    Result<double> parse_number();
    Result<double> parse_list_number();

    // length.rs
    Result<Length> parse_length();
    Result<Length> parse_list_length();

    // angle.rs
    Result<Angle> parse_angle();
    Result<Angle> parse_list_angle();

    // color.rs
    Result<Color> parse_color();
    std::optional<Color> try_parse_color();

    // funciri.rs
    Result<std::string_view> parse_iri();
    Result<std::string_view> parse_func_iri();

    // directional_position.rs
    Result<DirectionalPosition> parse_directional_position();

    // font.rs
    Result<std::vector<FontFamily>> parse_font_families();

    Result<double> parse_number_or_percent();
    Result<double> parse_list_number_or_percent();
    void skip_digits();
    void parse_list_separator();
};

} // namespace svgtypes