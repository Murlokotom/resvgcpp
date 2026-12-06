// Port of data-url/src/mime.rs (data-url 0.3.2)

#include "mime.hpp"

#include <cstdint>
#include <vector>

namespace data_url::mime {

namespace {

bool is_http_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

std::string_view trim_matches_http_ws(std::string_view s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && is_http_whitespace(s[b])) ++b;
    while (e > b && is_http_whitespace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::string_view trim_start_matches_http_ws(std::string_view s) {
    size_t b = 0;
    while (b < s.size() && is_http_whitespace(s[b])) ++b;
    return s.substr(b);
}

std::string_view trim_end_matches_http_ws(std::string_view s) {
    size_t e = s.size();
    while (e > 0 && is_http_whitespace(s[e - 1])) --e;
    return s.substr(0, e);
}

std::pair<std::string_view, std::optional<std::string_view>> split2(std::string_view s, char sep) {
    size_t pos = s.find(sep);
    if (pos == std::string_view::npos) return {s, std::nullopt};
    return {s.substr(0, pos), s.substr(pos + 1)};
}

// Copied from https://github.com/hyperium/mime/blob/v0.3.5/src/parse.rs#L293
constexpr bool IS_HTTP_TOKEN[256] = {
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, true,  false, true,  true,  true,  true,  true,  false, false, true,  true,  false, true,  true,  false,
    true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  false, false, false, false, false, false,
    false, true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,
    true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  false, false, false, true,  true,
    true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,
    true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  true,  false, true,  false, true,  false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
    false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, false,
};

bool only_http_token_code_points(std::string_view s) {
    for (char ch : s) {
        if (!IS_HTTP_TOKEN[static_cast<uint8_t>(ch)]) return false;
    }
    return true;
}

// Decode one UTF-8 scalar value starting at `i` (input is valid UTF-8 in practice;
// invalid bytes are treated as U+FFFD to keep the loop moving).
uint32_t next_char(std::string_view s, size_t& i) {
    uint8_t c = static_cast<uint8_t>(s[i]);
    if (c < 0x80) {
        ++i;
        return c;
    }
    size_t need = 0;
    uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) { need = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { need = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { need = 3; cp = c & 0x07; }
    else { ++i; return 0xFFFD; }
    if (i + need >= s.size()) { ++i; return 0xFFFD; }
    for (size_t k = 1; k <= need; ++k) {
        cp = (cp << 6) | (static_cast<uint8_t>(s[i + k]) & 0x3F);
    }
    i += need + 1;
    return cp;
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

bool valid_value(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        uint32_t c = next_char(s, i);
        if (!(c == '\t' || (c >= ' ' && c <= '~') || (c >= 0x80 && c <= 0xFF))) return false;
    }
    return true;
}

bool contains(const std::vector<std::pair<std::string, std::string>>& parameters,
              std::string_view name) {
    for (const auto& [n, _v] : parameters) {
        if (n == name) return true;
    }
    return false;
}

std::string to_ascii_lowercase(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

void parse_parameters(std::string_view s,
                      std::vector<std::pair<std::string, std::string>>& parameters) {
    // Pieces of `s.split(';')`, consumed by an index to mirror Rust's iterator.
    std::vector<std::string_view> pieces;
    {
        size_t start = 0;
        while (true) {
            size_t pos = s.find(';', start);
            if (pos == std::string_view::npos) {
                pieces.push_back(s.substr(start));
                break;
            }
            pieces.push_back(s.substr(start, pos - start));
            start = pos + 1;
        }
    }
    size_t piece_idx = 0;

    while (piece_idx < pieces.size()) {
        std::string_view piece = trim_start_matches_http_ws(pieces[piece_idx++]);
        auto [name, value_opt] = split2(piece, '=');
        bool name_valid = !name.empty() && only_http_token_code_points(name) &&
                          !contains(parameters, name);
        if (!value_opt) continue;
        std::string_view value = *value_opt;

        std::string parsed;
        if (!value.empty() && value.front() == '"') {
            std::string_view stripped = value.substr(1);
            std::string unescaped_value;
            unescaped_value.reserve(stripped.size() > 0 ? stripped.size() - 1 : 0);

            // `chars` is an index into `current` (the piece currently being scanned).
            std::string_view current = stripped;
            size_t ci = 0;
            bool closed = false;
            while (!closed) {
                while (ci < current.size()) {
                    uint32_t c = next_char(current, ci);
                    if (c == '"') {
                        closed = true;
                        break;
                    }
                    if (c == '\\') {
                        if (ci < current.size()) {
                            uint32_t n = next_char(current, ci);
                            append_utf8(unescaped_value, n);
                        } else if (piece_idx < pieces.size()) {
                            current = pieces[piece_idx++];
                            ci = 0;
                            unescaped_value.push_back(';');
                        } else {
                            unescaped_value.push_back('\\');
                        }
                        continue;
                    }
                    append_utf8(unescaped_value, c);
                }
                if (closed) break;
                if (piece_idx < pieces.size()) {
                    unescaped_value.push_back(';');
                    current = pieces[piece_idx++];
                    ci = 0;
                } else {
                    break;
                }
            }
            // NOTE: Rust checks `valid_value(value)` where `value` is still the
            // original (quoted) string at this point.
            if (!name_valid || !valid_value(value)) continue;
            parsed = std::move(unescaped_value);
        } else {
            std::string_view trimmed = trim_end_matches_http_ws(value);
            if (trimmed.empty()) continue;
            if (!name_valid || !valid_value(trimmed)) continue;
            parsed = std::string(trimmed);
        }

        parameters.emplace_back(to_ascii_lowercase(name), std::move(parsed));
    }
}

} // namespace

std::optional<Mime> mime_from_str(std::string_view s) {
    std::string_view trimmed = trim_matches_http_ws(s);

    auto [type_, rest] = split2(trimmed, '/');
    if (!(only_http_token_code_points(type_) && !type_.empty())) return std::nullopt;
    if (!rest) return std::nullopt;

    auto [subtype_raw, rest2] = split2(*rest, ';');
    std::string_view subtype = trim_end_matches_http_ws(subtype_raw);
    if (!(only_http_token_code_points(subtype) && !subtype.empty())) return std::nullopt;

    Mime mime;
    if (rest2) parse_parameters(*rest2, mime.parameters);
    mime.type_ = to_ascii_lowercase(type_);
    mime.subtype = to_ascii_lowercase(subtype);
    return mime;
}

std::string to_string(const Mime& mime) {
    std::string out = mime.type_;
    out.push_back('/');
    out += mime.subtype;
    for (const auto& [name, value] : mime.parameters) {
        out.push_back(';');
        out += name;
        out.push_back('=');
        if (only_http_token_code_points(value) && !value.empty()) {
            out += value;
        } else {
            out.push_back('"');
            for (char c : value) {
                if (c == '"' || c == '\\') out.push_back('\\');
                out.push_back(c);
            }
            out.push_back('"');
        }
    }
    return out;
}

} // namespace data_url::mime
