// Port of simplecss/src/lib.rs

#include "lib.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "stream.hpp"

namespace simplecss {

namespace {

// Port of lib.rs `consume_term`.
bool consume_term(Stream& s) {
    auto consume_digits = [](Stream& st) {
        while (auto d = st.curr_byte()) {
            if (*d < '0' || *d > '9') break;
            st.advance(1);
        }
    };

    auto c = s.curr_byte();
    if (!c) return false;

    switch (*c) {
        case '#': {
            s.advance(1);
            if (!s.consume_ident()) {
                // Try consume as a hex color.
                while (auto h = s.curr_byte()) {
                    if ((*h >= '0' && *h <= '9') || (*h >= 'a' && *h <= 'f') ||
                        (*h >= 'A' && *h <= 'F')) {
                        s.advance(1);
                    } else {
                        break;
                    }
                }
            }
            break;
        }
        case '+': case '-': case '0': case '1': case '2': case '3': case '4':
        case '5': case '6': case '7': case '8': case '9': case '.': {
            // Consume number.
            s.advance(1);
            consume_digits(s);
            if (s.curr_byte() == std::optional<uint8_t>('.')) {
                s.advance(1);
                consume_digits(s);
            }

            if (s.curr_byte() == std::optional<uint8_t>('%')) {
                s.advance(1);
            } else {
                // Consume suffix if any.
                (void)s.consume_ident();
            }
            break;
        }
        case '\'': case '"':
            if (!s.consume_string()) return false;
            break;
        case ',':
            s.advance(1);
            break;
        default:
            if (!s.consume_ident()) return false;

            // Consume function.
            if (s.curr_byte() == std::optional<uint8_t>('(')) {
                s.skip_bytes([](uint8_t ch) { return ch != ')'; });
                if (!s.consume_byte(')')) return false;
            }
            break;
    }

    return true;
}

// Port of lib.rs `consume_declaration`.
std::optional<Declaration> consume_declaration(Stream& s) {
    if (!s.skip_spaces_and_comments()) return std::nullopt;

    // Parse name.

    // https://snook.ca/archives/html_and_css/targetting_ie7
    if (s.curr_byte() == std::optional<uint8_t>('*')) s.advance(1);

    auto name = s.consume_ident();
    if (!name) return std::nullopt;

    if (!s.skip_spaces_and_comments()) return std::nullopt;
    if (!s.consume_byte(':')) return std::nullopt;
    if (!s.skip_spaces_and_comments()) return std::nullopt;

    // Parse value.
    size_t start = s.position();
    size_t end = s.position();
    while (consume_term(s)) {
        end = s.position();
        if (!s.skip_spaces_and_comments()) return std::nullopt;
    }
    std::string_view value = trim_spaces(s.slice_range(start, end));

    if (!s.skip_spaces_and_comments()) return std::nullopt;

    // Check for `important`.
    bool important = false;
    if (s.curr_byte() == std::optional<uint8_t>('!')) {
        s.advance(1);
        if (!s.skip_spaces_and_comments()) return std::nullopt;
        std::string_view tail = s.slice_tail();
        if (tail.size() >= 9 && tail.substr(0, 9) == "important") {
            s.advance(9);
            important = true;
        }
    }

    if (!s.skip_spaces_and_comments()) return std::nullopt;

    while (s.curr_byte() == std::optional<uint8_t>(';')) {
        s.advance(1);
        if (!s.skip_spaces_and_comments()) return std::nullopt;
    }

    if (!s.skip_spaces_and_comments()) return std::nullopt;

    if (value.empty()) return std::nullopt;

    return Declaration{*name, value, important};
}

// Port of lib.rs `consume_until_block_end`.
void consume_until_block_end(Stream& s) {
    // Block can have nested blocks, so we have to check for matching braces.
    unsigned braces = 0;
    while (!s.at_end()) {
        switch (s.curr_byte_unchecked()) {
            case '{':
                braces += 1;
                break;
            case '}':
                if (braces == 0) {
                    s.try_consume_byte('}');
                    return;
                }
                braces -= 1;
                break;
            default:
                break;
        }
        s.advance(1);
    }
    s.try_consume_byte('}');
}

// Port of lib.rs `consume_block`.
void consume_block(Stream& s) {
    s.try_consume_byte('{');
    consume_until_block_end(s);
}

// Port of lib.rs `consume_declarations`.
std::vector<Declaration> consume_declarations(Stream& s) {
    std::vector<Declaration> declarations;
    while (!s.at_end() && s.curr_byte() != std::optional<uint8_t>('}')) {
        auto decl = consume_declaration(s);
        if (decl) {
            declarations.push_back(*decl);
        } else {
            consume_until_block_end(s);
            break;
        }
    }
    return declarations;
}

// Port of lib.rs `consume_at_rule`.
bool consume_at_rule(Stream& s) {
    auto ident = s.consume_ident();
    if (!ident) return false;

    s.skip_bytes([](uint8_t c) { return c != ';' && c != '{'; });

    auto curr = s.curr_byte();
    if (!curr) return false;
    if (*curr == ';') {
        s.advance(1);
    } else if (*curr == '{') {
        consume_block(s);
    }
    return true;
}

// Port of lib.rs `consume_rule_set`.
bool consume_rule_set(Stream& s, std::vector<Rule>& rules) {
    size_t start_rule_idx = rules.size();

    for (;;) {
        auto curr = s.curr_byte();
        if (!curr) return false;
        if (*curr != ',' && start_rule_idx != rules.size()) break;
        if (*curr == ',') s.advance(1);

        size_t offset = 0;
        auto selector = Selector::parse_with_offset(s.slice_tail(), offset);
        s.advance(offset);
        s.skip_spaces();

        if (selector) {
            Rule rule;
            rule.selector = std::move(*selector);
            rules.push_back(std::move(rule));
        }

        curr = s.curr_byte();
        if (!curr) return false;
        if (*curr == '{') break;
        if (*curr == ',') continue;
        s.skip_bytes([](uint8_t c) { return c != '{'; });
        break;
    }

    s.try_consume_byte('{');

    auto declarations = consume_declarations(s);
    for (size_t i = start_rule_idx; i < rules.size(); ++i) {
        rules[i].declarations = declarations;
    }

    s.try_consume_byte('}');
    return true;
}

// Port of lib.rs `consume_statement`.
bool consume_statement(Stream& s, std::vector<Rule>& rules) {
    if (s.curr_byte() == std::optional<uint8_t>('@')) {
        s.advance(1);
        return consume_at_rule(s);
    }
    return consume_rule_set(s, rules);
}

} // namespace

bool DeclarationTokenizer::next(Declaration& out) {
    (void)stream_.skip_spaces_and_comments();

    if (stream_.at_end()) return false;

    auto d = consume_declaration(stream_);
    if (!d) {
        stream_.jump_to_end();
        return false;
    }

    out = *d;
    return true;
}

StyleSheet StyleSheet::parse(std::string_view text) {
    StyleSheet ss;
    ss.parse_more(text);
    return ss;
}

// Port of lib.rs `StyleSheet::parse_more`.
void StyleSheet::parse_more(std::string_view text) {
    Stream s(text);

    if (!s.skip_spaces_and_comments()) return;

    while (!s.at_end()) {
        if (!s.skip_spaces_and_comments()) break;
        if (s.at_end()) break;
        (void)consume_statement(s, rules);
    }

    // Remove empty rules.
    rules.erase(std::remove_if(rules.begin(), rules.end(),
                               [](const Rule& r) { return r.declarations.empty(); }),
                rules.end());

    // Sort the rules by specificity. Rust uses `sort_by_cached_key`, which is a
    // stable sort on the computed key.
    std::stable_sort(rules.begin(), rules.end(), [](const Rule& a, const Rule& b) {
        return a.selector.specificity() < b.selector.specificity();
    });
}

// Port of `impl fmt::Display for StyleSheet`.
std::string StyleSheet::to_string() const {
    std::string out;
    for (size_t i = 0; i < rules.size(); ++i) {
        const Rule& rule = rules[i];
        out += rule.selector.to_string();
        out += " { ";
        for (const Declaration& dec : rule.declarations) {
            out += std::string(dec.name) + ':' + std::string(dec.value);
            if (dec.important) out += " !important";
            out += ';';
        }
        out += " }";
        if (i + 1 != rules.size()) out += '\n';
    }
    return out;
}

} // namespace simplecss
