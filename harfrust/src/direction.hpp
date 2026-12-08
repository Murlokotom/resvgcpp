// Port of harfrust-0.16.1/src/direction.rs

#pragma once

#include <optional>
#include <string_view>

#include "script.hpp"

namespace harfrust {

/// Defines the direction in which text is to be read.
enum class Direction {
    /// Initial, unset direction.
    Invalid,
    /// Text is set horizontally from left to right.
    LeftToRight,
    /// Text is set horizontally from right to left.
    RightToLeft,
    /// Text is set vertically from top to bottom.
    TopToBottom,
    /// Text is set vertically from bottom to top.
    BottomToTop,
};

/// Port of `Direction::is_horizontal`.
[[nodiscard]] constexpr bool is_horizontal(Direction d) {
    switch (d) {
        case Direction::Invalid: return false;
        case Direction::LeftToRight: return true;
        case Direction::RightToLeft: return true;
        case Direction::TopToBottom: return false;
        case Direction::BottomToTop: return false;
    }
    return false;
}

/// Port of `Direction::is_vertical`.
[[nodiscard]] constexpr bool is_vertical(Direction d) { return !is_horizontal(d); }

/// Port of `Direction::is_forward`.
[[nodiscard]] constexpr bool is_forward(Direction d) {
    switch (d) {
        case Direction::Invalid: return false;
        case Direction::LeftToRight: return true;
        case Direction::RightToLeft: return false;
        case Direction::TopToBottom: return true;
        case Direction::BottomToTop: return false;
    }
    return false;
}

/// Port of `Direction::is_backward`.
[[nodiscard]] constexpr bool is_backward(Direction d) { return !is_forward(d); }

/// Port of `Direction::reverse`.
[[nodiscard]] constexpr Direction reverse(Direction d) {
    switch (d) {
        case Direction::Invalid: return Direction::Invalid;
        case Direction::LeftToRight: return Direction::RightToLeft;
        case Direction::RightToLeft: return Direction::LeftToRight;
        case Direction::TopToBottom: return Direction::BottomToTop;
        case Direction::BottomToTop: return Direction::TopToBottom;
    }
    return Direction::Invalid;
}

/// Port of `Direction::from_script`.
[[nodiscard]] inline std::optional<Direction> direction_from_script(Script script) {
    switch (script.value.value) {
        // Unicode-1.1 additions
        case Script::ARABIC.value.value: return Direction::RightToLeft;
        case Script::HEBREW.value.value: return Direction::RightToLeft;
        // Unicode-3.0 additions
        case Script::SYRIAC.value.value: return Direction::RightToLeft;
        case Script::THAANA.value.value: return Direction::RightToLeft;
        // Unicode-4.0 additions
        case Script::CYPRIOT.value.value: return Direction::RightToLeft;
        // Unicode-4.1 additions
        case Script::KHAROSHTHI.value.value: return Direction::RightToLeft;
        // Unicode-5.0 additions
        case Script::PHOENICIAN.value.value: return Direction::RightToLeft;
        case Script::NKO.value.value: return Direction::RightToLeft;
        // Unicode-5.1 additions
        case Script::LYDIAN.value.value: return Direction::RightToLeft;
        // Unicode-5.2 additions
        case Script::AVESTAN.value.value: return Direction::RightToLeft;
        case Script::IMPERIAL_ARAMAIC.value.value: return Direction::RightToLeft;
        case Script::INSCRIPTIONAL_PAHLAVI.value.value: return Direction::RightToLeft;
        case Script::INSCRIPTIONAL_PARTHIAN.value.value: return Direction::RightToLeft;
        case Script::OLD_SOUTH_ARABIAN.value.value: return Direction::RightToLeft;
        case Script::OLD_TURKIC.value.value: return Direction::RightToLeft;
        case Script::SAMARITAN.value.value: return Direction::RightToLeft;
        // Unicode-6.0 additions
        case Script::MANDAIC.value.value: return Direction::RightToLeft;
        // Unicode-6.1 additions
        case Script::MEROITIC_CURSIVE.value.value: return Direction::RightToLeft;
        case Script::MEROITIC_HIEROGLYPHS.value.value: return Direction::RightToLeft;
        // Unicode-7.0 additions
        case Script::MANICHAEAN.value.value: return Direction::RightToLeft;
        case Script::MENDE_KIKAKUI.value.value: return Direction::RightToLeft;
        case Script::NABATAEAN.value.value: return Direction::RightToLeft;
        case Script::OLD_NORTH_ARABIAN.value.value: return Direction::RightToLeft;
        case Script::PALMYRENE.value.value: return Direction::RightToLeft;
        case Script::PSALTER_PAHLAVI.value.value: return Direction::RightToLeft;
        // Unicode-8.0 additions
        case Script::HATRAN.value.value: return Direction::RightToLeft;
        // Unicode-9.0 additions
        case Script::ADLAM.value.value: return Direction::RightToLeft;
        // Unicode-11.0 additions
        case Script::HANIFI_ROHINGYA.value.value: return Direction::RightToLeft;
        case Script::OLD_SOGDIAN.value.value: return Direction::RightToLeft;
        case Script::SOGDIAN.value.value: return Direction::RightToLeft;
        // Unicode-12.0 additions
        case Script::ELYMAIC.value.value: return Direction::RightToLeft;
        // Unicode-13.0 additions
        case Script::CHORASMIAN.value.value: return Direction::RightToLeft;
        case Script::YEZIDI.value.value: return Direction::RightToLeft;
        // Unicode-14.0 additions
        case Script::OLD_UYGHUR.value.value: return Direction::RightToLeft;
        // Unicode-16.0 additions
        case Script::GARAY.value.value: return Direction::RightToLeft;
        // Unicode-17.0 additions
        case Script::SIDETIC.value.value: return Direction::RightToLeft;

        // https://github.com/harfbuzz/harfbuzz/issues/1000
        case Script::OLD_HUNGARIAN.value.value: return std::nullopt;
        case Script::OLD_ITALIC.value.value: return std::nullopt;
        case Script::RUNIC.value.value: return std::nullopt;
        case Script::TIFINAGH.value.value: return std::nullopt;

        default: return Direction::LeftToRight;
    }
}

/// Port of `FromStr for Direction`: HarfBuzz also matches only the first letter.
[[nodiscard]] inline std::optional<Direction> direction_from_str(std::string_view s) {
    if (s.empty()) return std::nullopt;
    char c = s[0];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    switch (c) {
        case 'l': return Direction::LeftToRight;
        case 'r': return Direction::RightToLeft;
        case 't': return Direction::TopToBottom;
        case 'b': return Direction::BottomToTop;
        default: return std::nullopt;
    }
}

} // namespace harfrust
