// Port of simplecss/src/lib.hpp (aggregates lib.rs, selector.rs, stream.rs).

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "stream.hpp"

namespace simplecss {

// Port of lib.rs `Error`. Only the variants the port distinguishes are named;
// the ones no caller branches on collapse into `Other`.
enum class ErrorKind {
    UnexpectedEndOfStream,
    InvalidByte,
    InvalidIdent,
    InvalidComment,
    UnexpectedSelector,
    UnexpectedCombinator,
    SelectorMissing,
    InvalidAttributeSelector,
    InvalidLanguagePseudoClass,
};

// Port of selector.rs `AttributeOperator`.
struct AttributeOperator {
    enum class Kind { Exists, Matches, Contains, StartsWith };

    Kind kind = Kind::Exists;
    std::string_view value;

    // Port of `impl AttributeOperator { fn matches }`.
    bool matches(std::string_view attr_value) const;
};

// Port of selector.rs `PseudoClass`. `Lang` carries its argument the way the
// Rust enum does; the other six are unit variants.
struct PseudoClass {
    enum class Kind { FirstChild, Link, Visited, Hover, Active, Focus, Lang };

    Kind kind = Kind::FirstChild;
    std::string_view lang;

    static PseudoClass first_child() { return PseudoClass{Kind::FirstChild, {}}; }
    static PseudoClass link() { return PseudoClass{Kind::Link, {}}; }
    static PseudoClass visited() { return PseudoClass{Kind::Visited, {}}; }
    static PseudoClass hover() { return PseudoClass{Kind::Hover, {}}; }
    static PseudoClass active() { return PseudoClass{Kind::Active, {}}; }
    static PseudoClass focus() { return PseudoClass{Kind::Focus, {}}; }
    static PseudoClass make_lang(std::string_view v) { return PseudoClass{Kind::Lang, v}; }

    bool operator==(const PseudoClass& o) const {
        return kind == o.kind && lang == o.lang;
    }
};

// Port of selector.rs `Element`. The Rust trait returns `Option<Self>` by value;
// C++ cannot return an unqualified base by value, so the accessors return
// pointers whose lifetime the implementation owns (see `XmlElementAdapter`).
struct Element {
    virtual ~Element() = default;
    virtual const Element* parent_element() const = 0;
    virtual const Element* prev_sibling_element() const = 0;
    virtual bool has_local_name(std::string_view name) const = 0;
    virtual bool attribute_matches(std::string_view local_name,
                                   const AttributeOperator& op) const = 0;
    virtual bool pseudo_class_matches(const PseudoClass& pc) const = 0;
};

// Port of selector.rs `Selector`.
class Selector {
public:
    // Port of selector.rs `parse`; `offset` receives the tokenizer position
    // (the Rust free function returns `(Option<Selector>, usize)`).
    static std::optional<Selector> parse_with_offset(std::string_view text, size_t& offset);
    // Port of `Selector::parse`.
    static std::optional<Selector> parse(std::string_view text);

    Selector() = default;

    // Port of `Selector::specificity`.
    std::array<uint8_t, 3> specificity() const;

    // Port of `Selector::matches`.
    bool matches(const Element& element) const;

    // Port of `impl fmt::Display for Selector`.
    std::string to_string() const;

    // Port of `Combinator` (selector.rs).
    enum class Combinator { None, Descendant, Child, AdjacentSibling };

    // Port of `SimpleSelectorType` and `SimpleSelector`.
    struct SimpleSelector {
        enum class Kind { Type, Universal };
        Kind kind = Kind::Universal;
        std::string_view type_name;

        // Port of `SubSelector`, kept in declaration order.
        struct Sub {
            enum class Kind { Attribute, PseudoClass } kind = Kind::Attribute;
            std::string_view name;
            AttributeOperator attr;
            PseudoClass pseudo;
        };
        std::vector<Sub> subselectors;
    };

    // Port of `Component`.
    struct Component {
        Combinator combinator = Combinator::None;
        SimpleSelector selector;
    };

    const std::vector<Component>& components() const { return components_; }

private:
    bool matches_impl(size_t idx, const Element& element) const;

    std::vector<Component> components_;
};

// Port of lib.rs `Declaration`.
struct Declaration {
    std::string_view name;
    std::string_view value;
    bool important = false;

    bool operator==(const Declaration& o) const {
        return name == o.name && value == o.value && important == o.important;
    }
};

// Port of lib.rs `Rule`.
struct Rule {
    Selector selector;
    std::vector<Declaration> declarations;
};

// Port of lib.rs `DeclarationTokenizer`.
class DeclarationTokenizer {
public:
    explicit DeclarationTokenizer(std::string_view text) : stream_(text) {}
    // Port of `Iterator for DeclarationTokenizer`; `false` = `None`.
    bool next(Declaration& out);

private:
    Stream stream_;
};

// Port of lib.rs `StyleSheet`.
class StyleSheet {
public:
    std::vector<Rule> rules;

    StyleSheet() = default;
    // Port of `StyleSheet::parse`.
    static StyleSheet parse(std::string_view text);
    // Port of `StyleSheet::parse_more`.
    void parse_more(std::string_view text);

    // Port of `impl fmt::Display for StyleSheet`.
    std::string to_string() const;
};

} // namespace simplecss
