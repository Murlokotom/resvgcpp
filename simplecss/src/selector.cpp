// Port of simplecss/src/selector.rs

#include "lib.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace simplecss {

namespace {

// Port of selector.rs `SelectorToken`.
struct SelectorToken {
    enum class Kind {
        UniversalSelector,
        TypeSelector,
        ClassSelector,
        IdSelector,
        AttributeSelector,
        PseudoClass,
        LangPseudoClass,
        DescendantCombinator,
        ChildCombinator,
        AdjacentCombinator,
    };

    Kind kind = Kind::UniversalSelector;
    std::string_view name;   // Type/Class/Id/Attribute/PseudoClass/Lang payload
    AttributeOperator attr;  // AttributeSelector payload
};

// Port of selector.rs `SelectorTokenizer`, including its `Iterator` impl.
//
// `next()` returns `false` for `None` and sets `error` when the Rust iterator
// yields `Err`. `stream` is exposed because `parse()` reports `stream.pos()`.
class SelectorTokenizer {
public:
    explicit SelectorTokenizer(std::string_view text)
        : stream(text), after_combinator(true), finished(false) {}

    bool next(SelectorToken& out, std::optional<ErrorKind>& error);

    Stream stream;
    bool after_combinator;
    bool finished;
};

bool SelectorTokenizer::next(SelectorToken& out, std::optional<ErrorKind>& error) {
    for (;;) {
        if (finished || stream.at_end()) {
            if (after_combinator) {
                after_combinator = false;
                error = ErrorKind::SelectorMissing;
                return true;  // Rust yields Some(Err(..))
            }
            return false;
        }

        auto fail = [&](ErrorKind e) {
            finished = true;
            error = e;
            return true;
        };

        switch (stream.curr_byte_unchecked()) {
            case '*':
                if (!after_combinator) return fail(ErrorKind::UnexpectedSelector);
                after_combinator = false;
                stream.advance(1);
                out = SelectorToken{SelectorToken::Kind::UniversalSelector, {}, {}};
                return true;

            case '#': {
                after_combinator = false;
                stream.advance(1);
                auto ident = stream.consume_ident();
                if (!ident) return fail(ErrorKind::InvalidIdent);
                out = SelectorToken{SelectorToken::Kind::IdSelector, *ident, {}};
                return true;
            }

            case '.': {
                after_combinator = false;
                stream.advance(1);
                auto ident = stream.consume_ident();
                if (!ident) return fail(ErrorKind::InvalidIdent);
                out = SelectorToken{SelectorToken::Kind::ClassSelector, *ident, {}};
                return true;
            }

            case '[': {
                after_combinator = false;
                stream.advance(1);
                auto ident = stream.consume_ident();
                if (!ident) return fail(ErrorKind::InvalidIdent);

                AttributeOperator op;
                auto curr = stream.curr_byte();
                if (!curr) return fail(ErrorKind::UnexpectedEndOfStream);

                switch (*curr) {
                    case ']':
                        op = AttributeOperator{AttributeOperator::Kind::Exists, {}};
                        break;
                    case '=': {
                        stream.advance(1);
                        auto value = stream.consume_string();
                        if (!value) return fail(ErrorKind::InvalidIdent);
                        op = AttributeOperator{AttributeOperator::Kind::Matches, *value};
                        break;
                    }
                    case '~': {
                        stream.advance(1);
                        if (!stream.consume_byte('=')) return fail(ErrorKind::InvalidByte);
                        auto value = stream.consume_string();
                        if (!value) return fail(ErrorKind::InvalidIdent);
                        op = AttributeOperator{AttributeOperator::Kind::Contains, *value};
                        break;
                    }
                    case '|': {
                        stream.advance(1);
                        if (!stream.consume_byte('=')) return fail(ErrorKind::InvalidByte);
                        auto value = stream.consume_string();
                        if (!value) return fail(ErrorKind::InvalidIdent);
                        op = AttributeOperator{AttributeOperator::Kind::StartsWith, *value};
                        break;
                    }
                    default:
                        return fail(ErrorKind::InvalidAttributeSelector);
                }

                if (!stream.consume_byte(']')) return fail(ErrorKind::InvalidByte);

                out = SelectorToken{SelectorToken::Kind::AttributeSelector, *ident, op};
                return true;
            }

            case ':': {
                after_combinator = false;
                stream.advance(1);
                auto ident = stream.consume_ident();
                if (!ident) return fail(ErrorKind::InvalidIdent);

                if (*ident == "lang") {
                    if (!stream.consume_byte('(')) return fail(ErrorKind::InvalidByte);
                    std::string_view lang =
                        stream.consume_bytes([](uint8_t c) { return c != ')'; });
                    lang = trim_spaces(lang);
                    if (!stream.consume_byte(')')) return fail(ErrorKind::InvalidByte);

                    if (lang.empty()) return fail(ErrorKind::InvalidLanguagePseudoClass);

                    out = SelectorToken{SelectorToken::Kind::LangPseudoClass, lang, {}};
                    return true;
                }

                out = SelectorToken{SelectorToken::Kind::PseudoClass, *ident, {}};
                return true;
            }

            case '>':
                if (after_combinator) return fail(ErrorKind::UnexpectedCombinator);
                stream.advance(1);
                after_combinator = true;
                out = SelectorToken{SelectorToken::Kind::ChildCombinator, {}, {}};
                return true;

            case '+':
                if (after_combinator) return fail(ErrorKind::UnexpectedCombinator);
                stream.advance(1);
                after_combinator = true;
                out = SelectorToken{SelectorToken::Kind::AdjacentCombinator, {}, {}};
                return true;

            case ' ':
            case '\t':
            case '\n':
            case '\r':
            case '\x0C': {
                stream.skip_spaces();

                if (after_combinator) continue;

                while (stream.curr_byte() == std::optional<uint8_t>('/')) {
                    if (!stream.skip_comment()) return fail(ErrorKind::InvalidComment);
                    stream.skip_spaces();
                }

                auto curr = stream.curr_byte();
                if (!curr || *curr == '>' || *curr == '+' || *curr == ',' || *curr == '{') {
                    continue;
                }

                if (after_combinator) return fail(ErrorKind::UnexpectedSelector);

                after_combinator = true;
                out = SelectorToken{SelectorToken::Kind::DescendantCombinator, {}, {}};
                return true;
            }

            case '/':
                if (stream.next_byte() == std::optional<uint8_t>('*')) {
                    if (!stream.skip_comment()) return fail(ErrorKind::InvalidComment);
                } else {
                    finished = true;
                }
                continue;

            case ',':
            case '{':
                finished = true;
                continue;

            default: {
                auto ident = stream.consume_ident();
                if (!ident) return fail(ErrorKind::InvalidIdent);

                if (!after_combinator) return fail(ErrorKind::UnexpectedSelector);

                after_combinator = false;
                out = SelectorToken{SelectorToken::Kind::TypeSelector, *ident, {}};
                return true;
            }
        }
    }
}

} // namespace

// Port of selector.rs `impl AttributeOperator { fn matches }`.
bool AttributeOperator::matches(std::string_view attr_value) const {
    switch (kind) {
        case Kind::Exists:
            return true;
        case Kind::Matches:
            return attr_value == value;
        case Kind::Contains: {
            // Rust: `value.split(' ').any(|s| s == v)` - a literal single-space
            // split, so empty segments count and only `' '` separates.
            size_t start = 0;
            for (;;) {
                size_t sp = attr_value.find(' ', start);
                std::string_view part = (sp == std::string_view::npos)
                    ? attr_value.substr(start)
                    : attr_value.substr(start, sp - start);
                if (part == value) return true;
                if (sp == std::string_view::npos) break;
                start = sp + 1;
            }
            return false;
        }
        case Kind::StartsWith:
            if (attr_value == value) return true;
            if (attr_value.size() > value.size() &&
                attr_value.substr(0, value.size()) == value) {
                return attr_value[value.size()] == '-';
            }
            return false;
    }
    return false;
}

// Port of selector.rs `Combinator` lives on `Selector`; these aliases keep the
using Combinator = Selector::Combinator;
using SimpleSelector = Selector::SimpleSelector;
using Component = Selector::Component;

namespace {

// Port of selector.rs `match_selector`.
bool match_selector(const SimpleSelector& selector, const Element& element) {
    if (selector.kind == SimpleSelector::Kind::Type) {
        if (!element.has_local_name(selector.type_name)) return false;
    }

    for (const auto& sub : selector.subselectors) {
        if (sub.kind == SimpleSelector::Sub::Kind::Attribute) {
            if (!element.attribute_matches(sub.name, sub.attr)) return false;
        } else {
            if (!element.pseudo_class_matches(sub.pseudo)) return false;
        }
    }
    return true;
}

} // namespace

// Port of selector.rs `Selector::matches_impl`.
bool Selector::matches_impl(size_t idx, const Element& element) const {
    const Component& component = components_[idx];

    if (!match_selector(component.selector, element)) return false;

    switch (component.combinator) {
        case Combinator::Descendant: {
            const Element* parent = element.parent_element();
            while (parent) {
                if (matches_impl(idx - 1, *parent)) return true;
                parent = parent->parent_element();
            }
            return false;
        }
        case Combinator::Child: {
            const Element* parent = element.parent_element();
            if (parent && matches_impl(idx - 1, *parent)) return true;
            return false;
        }
        case Combinator::AdjacentSibling: {
            const Element* prev = element.prev_sibling_element();
            if (prev && matches_impl(idx - 1, *prev)) return true;
            return false;
        }
        case Combinator::None:
            return true;
    }
    return false;
}

// Port of selector.rs `Selector::matches`.
bool Selector::matches(const Element& element) const {
    if (components_.empty()) return false;
    return matches_impl(components_.size() - 1, element);
}

// Port of selector.rs `parse`.
std::optional<Selector> Selector::parse_with_offset(std::string_view text, size_t& offset) {
    std::vector<Component> components;
    Combinator combinator = Combinator::None;

    SelectorTokenizer tokenizer(text);
    SelectorToken token;
    std::optional<ErrorKind> error;

    while (tokenizer.next(token, error)) {
        if (error) {
            // Rust warns and returns `(None, stream.pos())`.
            offset = tokenizer.stream.position();
            return std::nullopt;
        }

        auto add_sub = [&](const SimpleSelector::Sub& sub) {
            if (combinator == Combinator::None && !components.empty()) {
                components.back().selector.subselectors.push_back(sub);
            } else {
                Component c;
                c.combinator = combinator;
                c.selector.kind = SimpleSelector::Kind::Universal;
                c.selector.subselectors.push_back(sub);
                components.push_back(std::move(c));
                combinator = Combinator::None;
            }
        };

        switch (token.kind) {
            case SelectorToken::Kind::UniversalSelector: {
                Component c;
                c.combinator = combinator;
                c.selector.kind = SimpleSelector::Kind::Universal;
                components.push_back(std::move(c));
                combinator = Combinator::None;
                break;
            }
            case SelectorToken::Kind::TypeSelector: {
                Component c;
                c.combinator = combinator;
                c.selector.kind = SimpleSelector::Kind::Type;
                c.selector.type_name = token.name;
                components.push_back(std::move(c));
                combinator = Combinator::None;
                break;
            }
            case SelectorToken::Kind::ClassSelector: {
                SimpleSelector::Sub s;
                s.kind = SimpleSelector::Sub::Kind::Attribute;
                s.name = "class";
                s.attr = AttributeOperator{AttributeOperator::Kind::Contains, token.name};
                add_sub(s);
                break;
            }
            case SelectorToken::Kind::IdSelector: {
                SimpleSelector::Sub s;
                s.kind = SimpleSelector::Sub::Kind::Attribute;
                s.name = "id";
                s.attr = AttributeOperator{AttributeOperator::Kind::Matches, token.name};
                add_sub(s);
                break;
            }
            case SelectorToken::Kind::AttributeSelector: {
                SimpleSelector::Sub s;
                s.kind = SimpleSelector::Sub::Kind::Attribute;
                s.name = token.name;
                s.attr = token.attr;
                add_sub(s);
                break;
            }
            case SelectorToken::Kind::PseudoClass: {
                PseudoClass pc;
                if (token.name == "first-child") pc = PseudoClass::first_child();
                else if (token.name == "link") pc = PseudoClass::link();
                else if (token.name == "visited") pc = PseudoClass::visited();
                else if (token.name == "hover") pc = PseudoClass::hover();
                else if (token.name == "active") pc = PseudoClass::active();
                else if (token.name == "focus") pc = PseudoClass::focus();
                else {
                    // Port of the `_ => { warn!(..); return (None, pos) }` arm:
                    // an unsupported pseudo-class discards the whole selector.
                    offset = tokenizer.stream.position();
                    return std::nullopt;
                }

                SimpleSelector::Sub s;
                s.kind = SimpleSelector::Sub::Kind::PseudoClass;
                s.pseudo = pc;
                add_sub(s);
                break;
            }
            case SelectorToken::Kind::LangPseudoClass: {
                SimpleSelector::Sub s;
                s.kind = SimpleSelector::Sub::Kind::PseudoClass;
                s.pseudo = PseudoClass::make_lang(token.name);
                add_sub(s);
                break;
            }
            case SelectorToken::Kind::DescendantCombinator:
                combinator = Combinator::Descendant;
                break;
            case SelectorToken::Kind::ChildCombinator:
                combinator = Combinator::Child;
                break;
            case SelectorToken::Kind::AdjacentCombinator:
                combinator = Combinator::AdjacentSibling;
                break;
        }
    }

    offset = tokenizer.stream.position();

    if (components.empty()) return std::nullopt;
    if (components[0].combinator != Combinator::None) return std::nullopt;

    Selector sel;
    sel.components_ = std::move(components);
    return sel;
}

std::optional<Selector> Selector::parse(std::string_view text) {
    size_t offset = 0;
    return parse_with_offset(text, offset);
}

// Port of selector.rs `Selector::specificity`.
std::array<uint8_t, 3> Selector::specificity() const {
    std::array<uint8_t, 3> spec{0, 0, 0};

    for (const auto& component : components_) {
        if (component.selector.kind == SimpleSelector::Kind::Type) {
            spec[2] = saturating_add_u8(spec[2], 1);
        }

        for (const auto& sub : component.selector.subselectors) {
            if (sub.kind == SimpleSelector::Sub::Kind::Attribute && sub.name == "id") {
                spec[0] = saturating_add_u8(spec[0], 1);
            } else {
                spec[1] = saturating_add_u8(spec[1], 1);
            }
        }
    }

    return spec;
}

// Port of `impl fmt::Display for Selector`.
std::string Selector::to_string() const {
    std::string out;
    for (size_t i = 0; i < components_.size(); ++i) {
        const Component& component = components_[i];
        switch (component.combinator) {
            case Combinator::Descendant: out += ' '; break;
            case Combinator::Child: out += " > "; break;
            case Combinator::AdjacentSibling: out += " + "; break;
            case Combinator::None: break;
        }

        if (component.selector.kind == SimpleSelector::Kind::Universal) {
            out += '*';
        } else {
            out += component.selector.type_name;
        }

        for (const auto& sub : component.selector.subselectors) {
            if (sub.kind == SimpleSelector::Sub::Kind::Attribute) {
                if (sub.attr.kind == AttributeOperator::Kind::Exists) {
                    out += '[' + std::string(sub.name) + ']';
                } else if (sub.attr.kind == AttributeOperator::Kind::Matches) {
                    out += '[' + std::string(sub.name) + "='" + std::string(sub.attr.value) + "']";
                } else if (sub.attr.kind == AttributeOperator::Kind::Contains) {
                    out += '[' + std::string(sub.name) + "~='" + std::string(sub.attr.value) + "']";
                } else {
                    out += '[' + std::string(sub.name) + "|='" + std::string(sub.attr.value) + "']";
                }
            } else {
                switch (sub.pseudo.kind) {
                    case PseudoClass::Kind::FirstChild: out += ":first-child"; break;
                    case PseudoClass::Kind::Link: out += ":link"; break;
                    case PseudoClass::Kind::Visited: out += ":visited"; break;
                    case PseudoClass::Kind::Hover: out += ":hover"; break;
                    case PseudoClass::Kind::Active: out += ":active"; break;
                    case PseudoClass::Kind::Focus: out += ":focus"; break;
                    case PseudoClass::Kind::Lang:
                        out += ":lang(" + std::string(sub.pseudo.lang) + ")";
                        break;
                }
            }
        }
    }
    return out;
}

} // namespace simplecss
