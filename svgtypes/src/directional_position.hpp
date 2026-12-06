// Port of svgtypes/src/directional_position.rs

#pragma once

#include "error.hpp"
#include "length.hpp"
#include <string_view>

namespace svgtypes {

enum class DirectionalPosition {
    Top,
    Center,
    Bottom,
    Right,
    Left,
};

inline bool directional_position_is_horizontal(DirectionalPosition p) {
    return p == DirectionalPosition::Center || p == DirectionalPosition::Left || p == DirectionalPosition::Right;
}
inline bool directional_position_is_vertical(DirectionalPosition p) {
    return p == DirectionalPosition::Center || p == DirectionalPosition::Top || p == DirectionalPosition::Bottom;
}
inline Length length_from_directional_position(DirectionalPosition p) {
    switch (p) {
        case DirectionalPosition::Left:
        case DirectionalPosition::Top: return Length::new_(0.0, LengthUnit::Percent);
        case DirectionalPosition::Right:
        case DirectionalPosition::Bottom: return Length::new_(100.0, LengthUnit::Percent);
        case DirectionalPosition::Center: return Length::new_(50.0, LengthUnit::Percent);
    }
    return Length::new_(50.0, LengthUnit::Percent);
}

Result<DirectionalPosition> directional_position_from_str(std::string_view text);

} // namespace svgtypes
