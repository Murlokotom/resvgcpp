// Port of unicode-bidi-0.3.18/src/level.rs
//
// `Level` is a `u8` in a valid range: 0..=125 while explicit resolution runs,
// 0..=126 once implicit resolution may add one. Rust returns `Result` from every
// mutator; the port returns `bool` (false = `Error::OutOfRangeNumber`) and leaves
// the level unchanged on failure, which is what the callers all do.
#pragma once

#include <cstdint>

namespace unicode_bidi {

/// Port of `LTR_LEVEL`.
inline constexpr uint8_t LTR_LEVEL_NUMBER = 0;
/// Port of `RTL_LEVEL`.
inline constexpr uint8_t RTL_LEVEL_NUMBER = 1;
/// Port of `MAX_EXPLICIT_DEPTH`.
inline constexpr uint8_t MAX_EXPLICIT_DEPTH = 125;
/// Port of `MAX_IMPLICIT_DEPTH`.
inline constexpr uint8_t MAX_IMPLICIT_DEPTH = 126;

/// Port of `char_data::BidiClass`.
///
/// Declaration order matches the crate's generated table
/// (`char_data/tables.rs`), so the port reads the same way. The algorithm never
/// orders classes, only compares them, so the values are not load-bearing.
enum class BidiClass : uint8_t {
    AL,
    AN,
    B,
    BN,
    CS,
    EN,
    ES,
    ET,
    FSI,
    L,
    LRE,
    LRI,
    LRO,
    NSM,
    ON,
    PDF,
    PDI,
    R,
    RLE,
    RLI,
    RLO,
    S,
    WS,
};

/// Port of `Level`.
struct Level {
    uint8_t value = 0;

    /// Port of `Level::ltr`.
    static constexpr Level ltr() { return Level{LTR_LEVEL_NUMBER}; }
    /// Port of `Level::rtl`.
    static constexpr Level rtl() { return Level{RTL_LEVEL_NUMBER}; }

    /// Port of `Level::new`: valid up to `MAX_IMPLICIT_DEPTH`.
    static bool new_(uint8_t number, Level& out) {
        if (number > MAX_IMPLICIT_DEPTH) return false;
        out.value = number;
        return true;
    }
    /// Port of `Level::new_explicit`: valid up to `MAX_EXPLICIT_DEPTH`.
    static bool new_explicit(uint8_t number, Level& out) {
        if (number > MAX_EXPLICIT_DEPTH) return false;
        out.value = number;
        return true;
    }

    /// Port of `Level::number`.
    constexpr uint8_t number() const { return value; }
    /// Port of `Level::is_ltr`.
    constexpr bool is_ltr() const { return value % 2 == 0; }
    /// Port of `Level::is_rtl`.
    constexpr bool is_rtl() const { return value % 2 == 1; }

    /// Port of `Level::raise`.
    bool raise(uint8_t amount) {
        const unsigned sum = unsigned(value) + unsigned(amount);
        if (sum > MAX_IMPLICIT_DEPTH) return false;
        value = uint8_t(sum);
        return true;
    }
    /// Port of `Level::raise_explicit`.
    bool raise_explicit(uint8_t amount) {
        const unsigned sum = unsigned(value) + unsigned(amount);
        if (sum > MAX_EXPLICIT_DEPTH) return false;
        value = uint8_t(sum);
        return true;
    }
    /// Port of `Level::lower`.
    bool lower(uint8_t amount) {
        if (value < amount) return false;
        value = uint8_t(value - amount);
        return true;
    }

    /// Port of `Level::new_explicit_next_ltr`.
    bool new_explicit_next_ltr(Level& out) const {
        return new_explicit(uint8_t((unsigned(value) + 2) & ~1u), out);
    }
    /// Port of `Level::new_explicit_next_rtl`.
    bool new_explicit_next_rtl(Level& out) const {
        return new_explicit(uint8_t((unsigned(value) + 1) | 1u), out);
    }
    /// Port of `Level::new_lowest_ge_rtl`.
    bool new_lowest_ge_rtl(Level& out) const { return new_(uint8_t(value | 1u), out); }
    /// Port of `Level::bidi_class`.
    constexpr BidiClass bidi_class() const { return is_rtl() ? BidiClass::R : BidiClass::L; }

    bool operator==(const Level& o) const = default;
    bool operator!=(const Level& o) const = default;
    bool operator<(const Level& o) const { return value < o.value; }
    bool operator<=(const Level& o) const { return value <= o.value; }
    bool operator>(const Level& o) const { return value > o.value; }
    bool operator>=(const Level& o) const { return value >= o.value; }
};

/// Port of `level::has_rtl`.
inline bool has_rtl(const Level* levels, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (levels[i].is_rtl()) return true;
    }
    return false;
}

/// Port of `BidiClass`'s `is_removed_by_x9` (a `match` in `explicit.rs`).
constexpr bool is_removed_by_x9(BidiClass c) {
    return c == BidiClass::RLE || c == BidiClass::LRE || c == BidiClass::RLO ||
           c == BidiClass::LRO || c == BidiClass::PDF || c == BidiClass::BN;
}

/// Port of `BidiClass::is_isolate` (`is_isolate_initiator` plus `PDI` is
/// separate in the crate; this is the initiator test used by X5a/X5b).
constexpr bool is_isolate_initiator(BidiClass c) {
    return c == BidiClass::RLI || c == BidiClass::LRI || c == BidiClass::FSI;
}

/// Port of `BidiClass::is_neutral_or_isolate`.
constexpr bool is_neutral_or_isolate(BidiClass c) {
    return c == BidiClass::B || c == BidiClass::S || c == BidiClass::WS || c == BidiClass::ON ||
           c == BidiClass::LRI || c == BidiClass::RLI || c == BidiClass::FSI ||
           c == BidiClass::PDI;
}

} // namespace unicode_bidi
