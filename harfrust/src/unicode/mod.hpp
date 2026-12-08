// Port of harfrust-0.16.1/src/unicode/mod.rs
//
// The crate's Unicode property layer: canonical composition/decomposition,
// combining classes, scripts, general categories and the default-ignorable and
// variation-selector predicates. Everything here is data-driven; the two
// generated tables live in `ucd_table.hpp` and `emoji_table.hpp` and are
// produced by `resvgcpp/tools/gen-harfrust-unicode-tables.py`.
//
// Upstream has two interchangeable providers behind the `icu` feature: the
// `icu_properties`/`icu_normalizer` crates, or the inline `packtab` tables in
// `ucd_table.rs`. The crates build harfrust without that feature, so this port
// follows the `builtin` provider, which is the one the reference renderer runs.

#pragma once

#include <cstdint>
#include <optional>

#include "script.hpp"
#include "unicode/emoji_table.hpp"
#include "unicode/ucd_table.hpp"

namespace harfrust {
namespace unicode {

/// Port of `Codepoint`.
using Codepoint = uint32_t;

/// Port of `Decomposed`: one step of canonical decomposition.
///
/// C++ deviation: upstream is an enum with `Singleton(u32)` and `Pair(u32, u32)`
/// arms. The port keeps a single struct with an `is_pair` discriminant so the
/// call sites stay simple; the unused member is always zero, and the two
/// factory functions mirror the arms.
struct Decomposed {
    bool is_pair = false;
    uint32_t value = 0;
    uint32_t second = 0;

    /// Port of the `Singleton` arm.
    [[nodiscard]] static constexpr Decomposed singleton(uint32_t a) {
        return Decomposed{false, a, 0};
    }
    /// Port of the `Pair` arm.
    [[nodiscard]] static constexpr Decomposed pair(uint32_t a, uint32_t b) {
        return Decomposed{true, a, b};
    }
};

/// Port of `space_fallback`.
namespace space_fallback {
using SpaceCode = uint8_t;
inline constexpr uint8_t NOT_SPACE = 0;
inline constexpr uint8_t SPACE_EM = 1;
inline constexpr uint8_t SPACE_EM_2 = 2;
inline constexpr uint8_t SPACE_EM_3 = 3;
inline constexpr uint8_t SPACE_EM_4 = 4;
inline constexpr uint8_t SPACE_EM_5 = 5;
inline constexpr uint8_t SPACE_EM_6 = 6;
inline constexpr uint8_t SPACE_EM_16 = 16;
inline constexpr uint8_t SPACE_4_EM_18 = 17;
inline constexpr uint8_t SPACE = 18;
inline constexpr uint8_t SPACE_FIGURE = 19;
inline constexpr uint8_t SPACE_PUNCTUATION = 20;
inline constexpr uint8_t SPACE_NARROW = 21;
} // namespace space_fallback

/// Port of `GeneralCategory`.
///
/// A newtype over `u8` upstream; the numeric values are the encoding that
/// `utilities.rs` packs into glyph props, so they are kept as they are.
///
/// C++ deviation: the associated constants are `static const` and defined out
/// of class below. Inside the class the type is still incomplete, and C++
/// refuses `constexpr` members of the class's own type until it is complete.
struct GeneralCategory {
    uint8_t value = 0;

    static const GeneralCategory CONTROL;
    static const GeneralCategory FORMAT;
    static const GeneralCategory UNASSIGNED;
    static const GeneralCategory PRIVATE_USE;
    static const GeneralCategory SURROGATE;
    static const GeneralCategory LOWERCASE_LETTER;
    static const GeneralCategory MODIFIER_LETTER;
    static const GeneralCategory OTHER_LETTER;
    static const GeneralCategory TITLECASE_LETTER;
    static const GeneralCategory UPPERCASE_LETTER;
    static const GeneralCategory SPACING_MARK;
    static const GeneralCategory ENCLOSING_MARK;
    static const GeneralCategory NON_SPACING_MARK;
    static const GeneralCategory DECIMAL_NUMBER;
    static const GeneralCategory LETTER_NUMBER;
    static const GeneralCategory OTHER_NUMBER;
    static const GeneralCategory CONNECT_PUNCTUATION;
    static const GeneralCategory DASH_PUNCTUATION;
    static const GeneralCategory CLOSE_PUNCTUATION;
    static const GeneralCategory FINAL_PUNCTUATION;
    static const GeneralCategory INITIAL_PUNCTUATION;
    static const GeneralCategory OTHER_PUNCTUATION;
    static const GeneralCategory OPEN_PUNCTUATION;
    static const GeneralCategory CURRENCY_SYMBOL;
    static const GeneralCategory MODIFIER_SYMBOL;
    static const GeneralCategory MATH_SYMBOL;
    static const GeneralCategory OTHER_SYMBOL;
    static const GeneralCategory LINE_SEPARATOR;
    static const GeneralCategory PARAGRAPH_SEPARATOR;
    static const GeneralCategory SPACE_SEPARATOR;

    /// Port of `GeneralCategory::ASCII`.
    static const GeneralCategory ASCII[128];

    /// Port of `is_mark`.
    ///
    /// C++ deviation: not `constexpr`. The category constants are `static
    /// const` members of their own (then incomplete) type, so they cannot be
    /// read in a constant expression; Rust's `matches!` has no such limit.
    [[nodiscard]] bool is_mark() const {
        return value == SPACING_MARK.value || value == ENCLOSING_MARK.value ||
               value == NON_SPACING_MARK.value;
    }

    /// Port of `is_letter`.
    [[nodiscard]] bool is_letter() const {
        return value == LOWERCASE_LETTER.value || value == MODIFIER_LETTER.value ||
               value == OTHER_LETTER.value || value == TITLECASE_LETTER.value ||
               value == UPPERCASE_LETTER.value;
    }

    /// Port of `flag`.
    [[nodiscard]] constexpr uint32_t flag() const { return 1u << value; }

    /// Port of `flag_unsafe`: zero for categories past the 32 flag bits.
    [[nodiscard]] constexpr uint32_t flag_unsafe() const {
        return value < 32 ? (1u << value) : 0;
    }

    /// Port of `in_range_inclusive`.
    [[nodiscard]] constexpr bool in_range_inclusive(GeneralCategory start,
                                                   GeneralCategory end) const {
        // `(1 << (end + 1)) - (1 << start)`, computed in 32 bits as upstream.
        const uint32_t range_mask = (1u << (end.value + 1)) - (1u << start.value);
        return (flag_unsafe() & range_mask) != 0;
    }

    constexpr bool operator==(const GeneralCategory&) const = default;
};

inline constexpr GeneralCategory GeneralCategory::CONTROL{0};
inline constexpr GeneralCategory GeneralCategory::FORMAT{1};
inline constexpr GeneralCategory GeneralCategory::UNASSIGNED{2};
inline constexpr GeneralCategory GeneralCategory::PRIVATE_USE{3};
inline constexpr GeneralCategory GeneralCategory::SURROGATE{4};
inline constexpr GeneralCategory GeneralCategory::LOWERCASE_LETTER{5};
inline constexpr GeneralCategory GeneralCategory::MODIFIER_LETTER{6};
inline constexpr GeneralCategory GeneralCategory::OTHER_LETTER{7};
inline constexpr GeneralCategory GeneralCategory::TITLECASE_LETTER{8};
inline constexpr GeneralCategory GeneralCategory::UPPERCASE_LETTER{9};
inline constexpr GeneralCategory GeneralCategory::SPACING_MARK{10};
inline constexpr GeneralCategory GeneralCategory::ENCLOSING_MARK{11};
inline constexpr GeneralCategory GeneralCategory::NON_SPACING_MARK{12};
inline constexpr GeneralCategory GeneralCategory::DECIMAL_NUMBER{13};
inline constexpr GeneralCategory GeneralCategory::LETTER_NUMBER{14};
inline constexpr GeneralCategory GeneralCategory::OTHER_NUMBER{15};
inline constexpr GeneralCategory GeneralCategory::CONNECT_PUNCTUATION{16};
inline constexpr GeneralCategory GeneralCategory::DASH_PUNCTUATION{17};
inline constexpr GeneralCategory GeneralCategory::CLOSE_PUNCTUATION{18};
inline constexpr GeneralCategory GeneralCategory::FINAL_PUNCTUATION{19};
inline constexpr GeneralCategory GeneralCategory::INITIAL_PUNCTUATION{20};
inline constexpr GeneralCategory GeneralCategory::OTHER_PUNCTUATION{21};
inline constexpr GeneralCategory GeneralCategory::OPEN_PUNCTUATION{22};
inline constexpr GeneralCategory GeneralCategory::CURRENCY_SYMBOL{23};
inline constexpr GeneralCategory GeneralCategory::MODIFIER_SYMBOL{24};
inline constexpr GeneralCategory GeneralCategory::MATH_SYMBOL{25};
inline constexpr GeneralCategory GeneralCategory::OTHER_SYMBOL{26};
inline constexpr GeneralCategory GeneralCategory::LINE_SEPARATOR{27};
inline constexpr GeneralCategory GeneralCategory::PARAGRAPH_SEPARATOR{28};
inline constexpr GeneralCategory GeneralCategory::SPACE_SEPARATOR{29};

inline constexpr GeneralCategory GeneralCategory::ASCII[128] = {
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    CONTROL, CONTROL, CONTROL, CONTROL,
    SPACE_SEPARATOR, OTHER_PUNCTUATION, OTHER_PUNCTUATION, OTHER_PUNCTUATION,
    CURRENCY_SYMBOL, OTHER_PUNCTUATION, OTHER_PUNCTUATION, OTHER_PUNCTUATION,
    OPEN_PUNCTUATION, CLOSE_PUNCTUATION, OTHER_PUNCTUATION, MATH_SYMBOL,
    OTHER_PUNCTUATION, DASH_PUNCTUATION, OTHER_PUNCTUATION, OTHER_PUNCTUATION,
    DECIMAL_NUMBER, DECIMAL_NUMBER, DECIMAL_NUMBER, DECIMAL_NUMBER,
    DECIMAL_NUMBER, DECIMAL_NUMBER, DECIMAL_NUMBER, DECIMAL_NUMBER,
    DECIMAL_NUMBER, DECIMAL_NUMBER, OTHER_PUNCTUATION, OTHER_PUNCTUATION,
    MATH_SYMBOL, MATH_SYMBOL, MATH_SYMBOL, OTHER_PUNCTUATION,
    OTHER_PUNCTUATION, UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER,
    UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER,
    UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER,
    UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER,
    UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER,
    UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER,
    UPPERCASE_LETTER, UPPERCASE_LETTER, UPPERCASE_LETTER, OPEN_PUNCTUATION,
    OTHER_PUNCTUATION, CLOSE_PUNCTUATION, MODIFIER_SYMBOL, CONNECT_PUNCTUATION,
    MODIFIER_SYMBOL, LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER,
    LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER,
    LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER,
    LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER,
    LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER,
    LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER,
    LOWERCASE_LETTER, LOWERCASE_LETTER, LOWERCASE_LETTER, OPEN_PUNCTUATION,
    MATH_SYMBOL, CLOSE_PUNCTUATION, MATH_SYMBOL, CONTROL,
};

/// Port of the `combining_class` constants module.
///
/// C++ deviation: upstream spells this `mod combining_class`, which cannot
/// coexist with the `combining_class()` function of the same module name (in
/// Rust they live in different namespaces; in C++ one identifier is both). The
/// namespace gains a `_codes` suffix.
namespace combining_class_codes {
inline constexpr uint8_t NotReordered = 0;
inline constexpr uint8_t Overlay = 1;
inline constexpr uint8_t Nukta = 7;
inline constexpr uint8_t KanaVoicing = 8;
inline constexpr uint8_t Virama = 9;

inline constexpr uint8_t CCC10 = 10;
inline constexpr uint8_t CCC11 = 11;
inline constexpr uint8_t CCC12 = 12;
inline constexpr uint8_t CCC13 = 13;
inline constexpr uint8_t CCC14 = 14;
inline constexpr uint8_t CCC15 = 15;
inline constexpr uint8_t CCC16 = 16;
inline constexpr uint8_t CCC17 = 17;
inline constexpr uint8_t CCC18 = 18;
inline constexpr uint8_t CCC19 = 19;
inline constexpr uint8_t CCC20 = 20;
inline constexpr uint8_t CCC21 = 21;
inline constexpr uint8_t CCC22 = 22;
inline constexpr uint8_t CCC23 = 23;
inline constexpr uint8_t CCC24 = 24;
inline constexpr uint8_t CCC25 = 25;
inline constexpr uint8_t CCC26 = 26;

inline constexpr uint8_t CCC27 = 27;
inline constexpr uint8_t CCC28 = 28;
inline constexpr uint8_t CCC29 = 29;
inline constexpr uint8_t CCC30 = 30;
inline constexpr uint8_t CCC31 = 31;
inline constexpr uint8_t CCC32 = 32;
inline constexpr uint8_t CCC33 = 33;
inline constexpr uint8_t CCC34 = 34;
inline constexpr uint8_t CCC35 = 35;

inline constexpr uint8_t CCC36 = 36;

inline constexpr uint8_t CCC84 = 84;
inline constexpr uint8_t CCC91 = 91;

inline constexpr uint8_t CCC103 = 103;
inline constexpr uint8_t CCC107 = 107;

inline constexpr uint8_t CCC118 = 118;
inline constexpr uint8_t CCC122 = 122;

inline constexpr uint8_t CCC129 = 129;
inline constexpr uint8_t CCC130 = 130;
inline constexpr uint8_t CCC132 = 132;

inline constexpr uint8_t AttachedBelowLeft = 200;
inline constexpr uint8_t AttachedBelow = 202;
inline constexpr uint8_t AttachedAbove = 214;
inline constexpr uint8_t AttachedAboveRight = 216;
inline constexpr uint8_t BelowLeft = 218;
inline constexpr uint8_t Below = 220;
inline constexpr uint8_t BelowRight = 222;
inline constexpr uint8_t Left = 224;
inline constexpr uint8_t Right = 226;
inline constexpr uint8_t AboveLeft = 228;
inline constexpr uint8_t Above = 230;
inline constexpr uint8_t AboveRight = 232;
inline constexpr uint8_t DoubleBelow = 233;
inline constexpr uint8_t DoubleAbove = 234;

inline constexpr uint8_t IotaSubscript = 240;

inline constexpr uint8_t Invalid = 255;
} // namespace combining_class_codes

/// Port of the `modified_combining_class` constants module.
///
/// These are the *permuted* classes that `modified_combining_class` returns, not
/// the raw Unicode ones: Hebrew and Arabic marks are reordered so they sort the
/// way the SBL Hebrew and Arabic shaping rules expect. The shapers compare
/// against these values, so the numbers matter.
namespace modified_combining_class {
inline constexpr uint8_t CCC10 = 22;  // sheva
inline constexpr uint8_t CCC11 = 15;  // hataf segol
inline constexpr uint8_t CCC12 = 16;  // hataf patah
inline constexpr uint8_t CCC13 = 17;  // hataf qamats
inline constexpr uint8_t CCC14 = 23;  // hiriq
inline constexpr uint8_t CCC15 = 18;  // tsere
inline constexpr uint8_t CCC16 = 19;  // segol
inline constexpr uint8_t CCC17 = 20;  // patah
inline constexpr uint8_t CCC18 = 21;  // qamats & qamats qatan
inline constexpr uint8_t CCC19 = 14;  // holam
inline constexpr uint8_t CCC20 = 24;  // qubuts
inline constexpr uint8_t CCC21 = 12;  // dagesh
inline constexpr uint8_t CCC22 = 25;  // meteg
inline constexpr uint8_t CCC23 = 13;  // rafe
inline constexpr uint8_t CCC24 = 10;  // shin dot
inline constexpr uint8_t CCC25 = 11;  // sin dot
inline constexpr uint8_t CCC26 = 26;  // point varika

inline constexpr uint8_t CCC27 = 28;  // fathatan
inline constexpr uint8_t CCC28 = 29;  // dammatan
inline constexpr uint8_t CCC29 = 30;  // kasratan
inline constexpr uint8_t CCC30 = 31;  // fatha
inline constexpr uint8_t CCC31 = 32;  // damma
inline constexpr uint8_t CCC32 = 33;  // kasra
inline constexpr uint8_t CCC33 = 27;  // shadda
inline constexpr uint8_t CCC34 = 34;  // sukun
inline constexpr uint8_t CCC35 = 35;  // superscript alef

inline constexpr uint8_t CCC36 = 36;  // superscript alaph

inline constexpr uint8_t CCC84 = 4;    // Telugu length mark
inline constexpr uint8_t CCC91 = 5;    // Telugu ai length mark

inline constexpr uint8_t CCC103 = 3;   // Thai sara u / sara uu
inline constexpr uint8_t CCC107 = 107; // Thai mai *

inline constexpr uint8_t CCC118 = 118; // Lao sign u / sign uu
inline constexpr uint8_t CCC122 = 122; // Lao mai *

inline constexpr uint8_t CCC129 = 129; // Tibetan sign aa
inline constexpr uint8_t CCC130 = 132; // Tibetan sign i
inline constexpr uint8_t CCC132 = 131; // Tibetan sign u
} // namespace modified_combining_class

// ---- property lookups ----------------------------------------------------

/// Port of `general_category_for` (the `builtin` provider).
[[nodiscard]] inline GeneralCategory general_category_for(uint32_t c) {
    return GeneralCategory{ucd_gc(c)};
}

/// Port of `combining_class_for`.
[[nodiscard]] inline uint8_t combining_class_for(uint32_t c) { return ucd_ccc(c); }

/// Port of `script_for`.
[[nodiscard]] inline Script script_for(uint32_t c) { return ucd_sc_map[ucd_sc(c)]; }

/// Port of `CharExt::vertical`: the vertical presentation form of a character,
/// where Unicode gives one.
[[nodiscard]] std::optional<uint32_t> vertical_for(uint32_t c);

/// Port of `mirroring_for`.
[[nodiscard]] inline std::optional<Codepoint> mirroring_for(uint32_t c) {
    const int32_t delta = ucd_bmg(c);
    if (delta == 0) return std::nullopt;
    return static_cast<uint32_t>(static_cast<int32_t>(c) + delta);
}

// ---- code point encodings (port of algs.rs) ------------------------------

/// Port of `HB_CODEPOINT_ENCODE3`.
[[nodiscard]] constexpr uint64_t encode3(uint32_t x, uint32_t y, uint32_t z) {
    return (static_cast<uint64_t>(x) << 42) | (static_cast<uint64_t>(y) << 21) | z;
}
/// Port of `HB_CODEPOINT_DECODE3_1`.
[[nodiscard]] constexpr uint32_t decode3_1(uint64_t v) {
    return static_cast<uint32_t>(v >> 42);
}
/// Port of `HB_CODEPOINT_DECODE3_2`.
[[nodiscard]] constexpr uint32_t decode3_2(uint64_t v) {
    return static_cast<uint32_t>((v >> 21) & 0x001FFFFF);
}
/// Port of `HB_CODEPOINT_DECODE3_3`.
[[nodiscard]] constexpr uint32_t decode3_3(uint64_t v) {
    return static_cast<uint32_t>(v & 0x001FFFFF);
}

/// Port of `HB_CODEPOINT_ENCODE3_11_7_14`.
[[nodiscard]] constexpr uint32_t encode3_11_7_14(uint32_t x, uint32_t y, uint32_t z) {
    return ((x & 0x07FF) << 21) | ((y & 0x007F) << 14) | (z & 0x3FFF);
}
/// Port of `HB_CODEPOINT_DECODE3_11_7_14_1`.
[[nodiscard]] constexpr uint32_t decode3_11_7_14_1(uint32_t v) { return v >> 21; }
/// Port of `HB_CODEPOINT_DECODE3_11_7_14_2`.
[[nodiscard]] constexpr uint32_t decode3_11_7_14_2(uint32_t v) {
    return ((v >> 14) & 0x007F) | 0x0300;
}
/// Port of `HB_CODEPOINT_DECODE3_11_7_14_3`.
[[nodiscard]] constexpr uint32_t decode3_11_7_14_3(uint32_t v) { return v & 0x3FFF; }

// ---- public API ----------------------------------------------------------

/// Port of `compose`: canonical composition of two code points.
[[nodiscard]] std::optional<uint32_t> compose(uint32_t a, uint32_t b);

/// Port of `decompose`: one step of canonical decomposition.
[[nodiscard]] std::optional<Decomposed> decompose(uint32_t codepoint);

/// Port of `combining_class`.
[[nodiscard]] inline uint8_t combining_class(uint32_t codepoint) {
    return combining_class_for(codepoint);
}

/// Port of `script`: values outside the Unicode range are unknown.
[[nodiscard]] inline Script script(uint32_t codepoint) {
    if (codepoint > 0x10FFFF) return Script::UNKNOWN;
    return script_for(codepoint);
}

/// Port of `CharExt`.
///
/// Rust implements these as trait methods on `Codepoint`; C++ has no inherent
/// methods on built-in types, so they are free functions in a namespace.
namespace char_ext {

/// Port of `CharExt::script`.
[[nodiscard]] inline Script script(uint32_t c) { return script_for(c); }
/// Port of `CharExt::general_category`.
[[nodiscard]] inline GeneralCategory general_category(uint32_t c) {
    return general_category_for(c);
}
/// Port of `CharExt::combining_class`.
[[nodiscard]] inline uint8_t combining_class(uint32_t c) { return combining_class_for(c); }
/// Port of `CharExt::mirroring`.
[[nodiscard]] inline std::optional<Codepoint> mirroring(uint32_t c) {
    return mirroring_for(c);
}
/// Port of `CharExt::space_fallback`.
[[nodiscard]] inline space_fallback::SpaceCode space_fallback(uint32_t c) {
    using namespace space_fallback;
    switch (c) {
        case 0x0020: return SPACE;
        case 0x00A0: return SPACE;
        case 0x2000: return SPACE_EM_2;
        case 0x2001: return SPACE_EM;
        case 0x2002: return SPACE_EM_2;
        case 0x2003: return SPACE_EM;
        case 0x2004: return SPACE_EM_3;
        case 0x2005: return SPACE_EM_4;
        case 0x2006: return SPACE_EM_6;
        case 0x2007: return SPACE_FIGURE;
        case 0x2008: return SPACE_PUNCTUATION;
        case 0x2009: return SPACE_EM_5;
        case 0x200A: return SPACE_EM_16;
        case 0x202F: return SPACE_NARROW;
        case 0x205F: return SPACE_4_EM_18;
        case 0x3000: return SPACE_EM;
        default: return NOT_SPACE;
    }
}
/// Port of `CharExt::modified_combining_class`.
[[nodiscard]] uint8_t modified_combining_class(uint32_t c);
/// Port of `CharExt::is_emoji_extended_pictographic`.
[[nodiscard]] inline bool is_emoji_extended_pictographic(uint32_t c) {
    return emoji_is_extended_pictographic_u8(c) != 0;
}
/// Port of `CharExt::is_default_ignorable`.
[[nodiscard]] bool is_default_ignorable(uint32_t c);
/// Port of `CharExt::is_variation_selector`.
[[nodiscard]] inline bool is_variation_selector(uint32_t c) {
    return (c >= 0x0FE00 && c <= 0x0FE0F) || (c >= 0xE0100 && c <= 0xE01EF);
}
/// Port of `CharExt::vertical`.
[[nodiscard]] std::optional<Codepoint> vertical(uint32_t c);

} // namespace char_ext

} // namespace unicode
} // namespace harfrust
