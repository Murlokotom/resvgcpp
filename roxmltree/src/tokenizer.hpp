#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <optional>
#include <vector>
#include <functional>

#include "lib.hpp"

namespace roxmltree::tokenizer {

struct StrSpan {
    std::string_view text;
    size_t start = 0;
    size_t end = 0;
    StrSpan() = default;
    StrSpan(std::string_view t, size_t s, size_t e) : text(t), start(s), end(e) {}
    std::string_view as_str() const { return text.substr(start, end - start); }
    size_t len() const { return end - start; }
    bool empty() const { return end <= start; }
};

struct Reference {
    enum class Kind { Char, Entity } kind = Kind::Char;
    char32_t ch = 0;
    std::string_view entity;
};

struct Stream {
    std::string_view text;
    size_t pos = 0;
    size_t end = 0;

    Stream() = default;
    explicit Stream(std::string_view t) : text(t), pos(0), end(t.size()) {}

    bool at_end() const { return pos >= end; }
    uint8_t curr_byte() const { return at_end() ? 0 : static_cast<uint8_t>(text[pos]); }
    uint8_t curr_byte_unchecked() const { return static_cast<uint8_t>(text[pos]); }
    bool starts_with(std::string_view s) const {
        if (pos + s.size() > end) return false;
        for (size_t i = 0; i < s.size(); ++i) if (text[pos + i] != s[i]) return false;
        return true;
    }
    bool starts_with_space() const {
        if (at_end()) return false;
        const auto b = curr_byte_unchecked();
        return b == ' ' || b == '\n' || b == '\t' || b == '\r';
    }
    void advance(size_t n) { pos += n; }
    void skip_spaces() { while (starts_with_space()) ++pos; }
    std::string_view slice_back(size_t start_pos) const { return text.substr(start_pos, pos - start_pos); }
    StrSpan slice_back_span(size_t start_pos) const { return StrSpan(text, start_pos, pos); }
    TextPos gen_text_pos() const;
};

struct Token {
    enum class Kind {
        ProcessingInstruction,
        Comment,
        EntityDeclaration,
        ElementStart,
        Attribute,
        ElementEnd,
        Text,
        Cdata,
    } kind = Kind::Text;

    // PI
    std::string_view pi_target;
    std::optional<std::string_view> pi_value;
    // comment/text
    std::string_view text;
    // entity decl
    std::string_view entity_name;
    std::string_view entity_value;
    // element start/attr/end
    std::string_view prefix;
    std::string_view local;
    StrSpan attr_value;
    // common
    size_t range_start = 0;
    size_t range_end = 0;
    uint16_t qname_len = 0;
    uint8_t eq_len = 0;
    bool element_end_close = false; // </name>
    bool element_end_empty = false; // />
};

struct XmlEvents {
    virtual ~XmlEvents() = default;
    virtual bool token(const Token& t, Error* err) = 0;
};

bool parse(std::string_view text, bool allow_dtd, XmlEvents& events, Error* err);

} // namespace roxmltree::tokenizer
