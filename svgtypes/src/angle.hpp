// Port of svgtypes/src/angle.rs

#pragma once

#include "error.hpp"
#include <string_view>

namespace svgtypes {

struct Stream;

enum class AngleUnit {
    Degrees,
    Gradians,
    Radians,
    Turns,
};

struct Angle {
    double number = 0.0;
    AngleUnit unit = AngleUnit::Degrees;

    static Angle new_(double number, AngleUnit unit) { return {number, unit}; }
    double to_degrees() const;
    bool operator==(const Angle&) const = default;
};

Result<Angle> parse_angle(Stream& s);
Result<Angle> parse_list_angle(Stream& s);
Result<Angle> angle_from_str(std::string_view text);

} // namespace svgtypes