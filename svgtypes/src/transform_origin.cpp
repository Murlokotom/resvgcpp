// Port of svgtypes/src/transform_origin.rs

#include "transform_origin.hpp"
#include "stream.hpp"
#include "directional_position.hpp"
#include <optional>

namespace svgtypes {

struct Position {
    enum class Kind { Length, DirectionalPosition };
    Kind kind = Kind::Length;
    Length len{};
    DirectionalPosition dp = DirectionalPosition::Center;

    static Position length(Length l) { return {Kind::Length, l, DirectionalPosition::Center}; }
    static Position dir(DirectionalPosition d) { return {Kind::DirectionalPosition, {}, d}; }

    bool is_vertical() const {
        if (kind == Kind::Length) return true;
        return directional_position_is_vertical(dp);
    }
    bool is_horizontal() const {
        if (kind == Kind::Length) return true;
        return directional_position_is_horizontal(dp);
    }
    Length to_length() const {
        if (kind == Kind::Length) return len;
        return length_from_directional_position(dp);
    }
};

std::variant<TransformOrigin, TransformOriginError> transform_origin_from_str(std::string_view text) {
    Stream stream(text);
    stream.skip_spaces();

    if (stream.at_end()) {
        return TransformOriginError::MissingParameters;
    }

    auto parse_part = [&](Stream& s) -> std::optional<Position> {
        // try directional position first
        size_t pos = s.pos();
        auto dp = s.parse_directional_position();
        if (dp.is_ok()) return Position::dir(dp.unwrap());
        // reset? parse_directional_position doesn't advance on error except skip_spaces already done; 
        // it leaves pos at same spot after skip_spaces. Our parse_directional_position does skip_spaces() at start.
        // Ensure we're at pos (skip_spaces is idempotent but pos may be same)
        s.pos_ = pos; // restore
        s.skip_spaces();
        auto l = s.parse_length();
        if (l.is_ok()) return Position::length(l.unwrap());
        return std::nullopt;
    };

    auto p1o = parse_part(stream);
    if (!p1o.has_value()) return TransformOriginError::InvalidParameters;
    Position p1 = *p1o;

    std::optional<Position> second_arg;
    std::optional<Length> third_arg;

    if (!stream.at_end()) {
        stream.skip_spaces();
        stream.parse_list_separator();
        auto p2o = parse_part(stream);
        if (!p2o.has_value()) return TransformOriginError::InvalidParameters;
        second_arg = p2o;
    }

    if (!stream.at_end()) {
        stream.skip_spaces();
        stream.parse_list_separator();
        auto l3 = stream.parse_length();
        if (l3.is_err()) return TransformOriginError::InvalidParameters;
        third_arg = l3.unwrap();
    }

    stream.skip_spaces();

    if (!stream.at_end()) {
        return TransformOriginError::InvalidParameters;
    }

    if (!second_arg.has_value()) {
        Length x_offset, y_offset;
        if (p1.is_horizontal()) {
            x_offset = p1.to_length();
            y_offset = length_from_directional_position(DirectionalPosition::Center);
        } else {
            x_offset = length_from_directional_position(DirectionalPosition::Center);
            y_offset = p1.to_length();
        }
        return TransformOrigin::new_(x_offset, y_offset, Length::new_(0.0, LengthUnit::Px));
    } else {
        Position p2 = *second_arg;
        if (third_arg.has_value()) {
            if (third_arg->unit == LengthUnit::Percent) {
                return TransformOriginError::ZIndexIsPercentage;
            }
        }
        Length length = third_arg.value_or(Length::new_(0.0, LengthUnit::Px));

        auto check = [](const Position& pos) -> bool {
            if (pos.kind == Position::Kind::Length) return true;
            return pos.dp == DirectionalPosition::Center;
        };

        bool only_keyword_is_center = check(p1) && check(p2);

        if (only_keyword_is_center) {
            return TransformOrigin::new_(p1.to_length(), p2.to_length(), length);
        } else {
            // There is at least one of `left`, `right`, `top`, or `bottom`
            if (p1.is_horizontal() && p2.is_vertical()) {
                return TransformOrigin::new_(p1.to_length(), p2.to_length(), length);
            } else if (p1.is_vertical() && p2.is_horizontal()) {
                return TransformOrigin::new_(p2.to_length(), p1.to_length(), length);
            } else {
                return TransformOriginError::InvalidParameters;
            }
        }
    }
}

} // namespace svgtypes
