// Port of svgtypes/src/angle.rs

#include "angle.hpp"
#include "stream.hpp"
#include <numbers>
#include <cmath>

namespace svgtypes {

double Angle::to_degrees() const {
    switch (unit) {
        case AngleUnit::Degrees: return number;
        case AngleUnit::Gradians: return number * 180.0 / 200.0;
        case AngleUnit::Radians: return number * 180.0 / 3.14159265358979323846;
        case AngleUnit::Turns: return number * 360.0;
    }
    return number;
}

Result<Angle> Stream::parse_angle() {
    skip_spaces();

    auto n = parse_number();
    if (n.is_err()) return n.unwrap_err();
    double num = n.unwrap();

    if (at_end()) return Angle::new_(num, AngleUnit::Degrees);

    AngleUnit u = AngleUnit::Degrees;
    if (starts_with("deg")) { advance(3); u = AngleUnit::Degrees; }
    else if (starts_with("grad")) { advance(4); u = AngleUnit::Gradians; }
    else if (starts_with("rad")) { advance(3); u = AngleUnit::Radians; }
    else if (starts_with("turn")) { advance(4); u = AngleUnit::Turns; }
    else { u = AngleUnit::Degrees; }

    return Angle::new_(num, u);
}

Result<Angle> Stream::parse_list_angle() {
    if (at_end()) return Error::UnexpectedEndOfStream();
    auto a = parse_angle();
    if (a.is_err()) return a.unwrap_err();
    skip_spaces();
    parse_list_separator();
    return a.unwrap();
}

Result<Angle> parse_angle(Stream& s) { return s.parse_angle(); }
Result<Angle> parse_list_angle(Stream& s) { return s.parse_list_angle(); }

Result<Angle> angle_from_str(std::string_view text) {
    Stream s(text);
    auto a = s.parse_angle();
    if (a.is_err()) return a.unwrap_err();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return Angle::new_(a.unwrap().number, a.unwrap().unit);
}

} // namespace svgtypes