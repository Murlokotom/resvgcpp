// Port of svgtypes/src/filter_functions.rs

#include "filter_functions.hpp"

namespace svgtypes {

std::string to_string(const FilterValueListParserError& e) {
    switch (e.kind) {
        case FilterValueListParserError::Kind::PercentageValue:
            return "a percentage value detected at position " + std::to_string(e.pos);
        case FilterValueListParserError::Kind::NegativeValue:
            return "a negative value detected at position " + std::to_string(e.pos);
        case FilterValueListParserError::Kind::InvalidAngle:
            return "an invalid angle at position " + std::to_string(e.pos);
        case FilterValueListParserError::Kind::MissingDropShadowOffset:
            return "drop-shadow offset values are expected at position " + std::to_string(e.pos);
        case FilterValueListParserError::Kind::InvalidUrl:
            return "an invalid url at position " + std::to_string(e.pos);
        case FilterValueListParserError::Kind::StreamError:
            return to_string(e.stream_error);
    }
    return "filter-value-list parsing error";
}

static Result<Length, FilterValueListParserError> parse_filter_length(Stream& s) {
    size_t start = s.pos();
    auto l = s.parse_length();
    if (l.is_err()) return FilterValueListParserError::from_error(l.unwrap_err());
    if (l.unwrap().unit == LengthUnit::Percent) {
        return FilterValueListParserError::percentage(s.calc_char_pos_at(start));
    }
    return l.unwrap();
}

static Result<Length, FilterValueListParserError> parse_filter_positive_length(Stream& s) {
    size_t start = s.pos();
    auto l = s.parse_length();
    if (l.is_err()) return FilterValueListParserError::from_error(l.unwrap_err());
    Length v = l.unwrap();
    if (v.number < 0.0) return FilterValueListParserError::negative(s.calc_char_pos_at(start));
    if (v.unit == LengthUnit::Percent) return FilterValueListParserError::percentage(s.calc_char_pos_at(start));
    return v;
}

static Result<double, FilterValueListParserError> parse_generic_color_func(Stream& s) {
    if (s.is_curr_byte_eq(')')) return 1.0;
    size_t start = s.pos();
    auto n = s.parse_number_or_percent();
    if (n.is_err()) return FilterValueListParserError::from_error(n.unwrap_err());
    double v = n.unwrap();
    if (v < 0.0) return FilterValueListParserError::negative(s.calc_char_pos_at(start));
    return v;
}

static Result<Angle, FilterValueListParserError> parse_filter_angle(Stream& s) {
    s.skip_spaces();
    size_t start = s.pos();
    auto n = s.parse_number();
    if (n.is_err()) return FilterValueListParserError::from_error(n.unwrap_err());
    double num = n.unwrap();

    AngleUnit u = AngleUnit::Degrees;
    if (s.starts_with("deg")) { s.advance(3); u = AngleUnit::Degrees; }
    else if (s.starts_with("grad")) { s.advance(4); u = AngleUnit::Gradians; }
    else if (s.starts_with("rad")) { s.advance(3); u = AngleUnit::Radians; }
    else if (s.starts_with("turn")) { s.advance(4); u = AngleUnit::Turns; }
    else {
        // Only zero value allowed to be unit-less.
        if (num == 0.0) u = AngleUnit::Degrees;
        else return FilterValueListParserError::invalid_angle(s.calc_char_pos_at(start));
    }

    return Angle::new_(num, u);
}

// parse_drop_shadow_func inlined in next() for easier stream copy handling.

std::optional<Result<FilterValue, FilterValueListParserError>> FilterValueListParser::next() {
    stream.skip_spaces();
    if (stream.at_end()) return std::nullopt;

    if (stream.starts_with("none")) {
        stream.advance(4);
        stream.skip_spaces();
        if (stream.at_end()) return std::nullopt;
        stream.jump_to_end();
        return Result<FilterValue, FilterValueListParserError>(FilterValueListParserError::from_error(Error::InvalidValue()));
    }

    auto parse_next_impl = [&]() -> Result<FilterValue, FilterValueListParserError> {
        Stream& s = stream;
        size_t start = s.pos();
        auto name = s.consume_ascii_ident();
        s.skip_spaces();
        auto cb1 = s.consume_byte('(');
        if (cb1.is_err()) return FilterValueListParserError::from_error(cb1.unwrap_err());
        s.skip_spaces();

        Result<FilterValue, FilterValueListParserError> value = FilterValue::blur_(Length::zero());

        if (name == "blur") {
            if (s.is_curr_byte_eq(')')) {
                value = FilterValue::blur_(Length::zero());
            } else {
                auto v = parse_filter_positive_length(s);
                if (v.is_err()) return v.unwrap_err();
                value = FilterValue::blur_(v.unwrap());
            }
        } else if (name == "drop-shadow") {
            if (s.is_curr_byte_eq(')')) {
                return FilterValueListParserError::missing_drop_shadow_offset(s.calc_char_pos());
            }
            std::optional<Color> color;
            bool is_current_color = false;
            auto tc = s.try_parse_color();
            if (tc.has_value()) { color = *tc; s.skip_spaces(); }
            else if (s.starts_with("currentColor")) { is_current_color = true; s.advance(12); s.skip_spaces(); }

            auto dx = parse_filter_length(s); if (dx.is_err()) return dx.unwrap_err();
            s.skip_spaces();
            auto dy = parse_filter_length(s); if (dy.is_err()) return dy.unwrap_err();
            s.skip_spaces();

            Length std_dev = Length::zero();
            {
                Stream copy = s;
                auto sd = parse_filter_positive_length(copy);
                if (sd.is_ok()) { std_dev = sd.unwrap(); s = copy; s.skip_spaces(); }
            }

            if (!color.has_value() && !is_current_color) {
                auto tc2 = s.try_parse_color();
                if (tc2.has_value()) { color = *tc2; s.skip_spaces(); }
                else if (s.starts_with("currentColor")) { s.advance(12); s.skip_spaces(); }
            }
            value = FilterValue::drop_shadow_(color, dx.unwrap(), dy.unwrap(), std_dev);
        } else if (name == "hue-rotate") {
            if (s.is_curr_byte_eq(')')) {
                value = FilterValue::hue_rotate(Angle::new_(0.0, AngleUnit::Degrees));
            } else {
                auto v = parse_filter_angle(s); if (v.is_err()) return v.unwrap_err();
                value = FilterValue::hue_rotate(v.unwrap());
            }
        } else if (name == "brightness") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::brightness(v.unwrap()); }
        else if (name == "contrast") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::contrast(v.unwrap()); }
        else if (name == "grayscale") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::grayscale(v.unwrap()); }
        else if (name == "invert") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::invert(v.unwrap()); }
        else if (name == "opacity") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::opacity(v.unwrap()); }
        else if (name == "saturate") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::saturate(v.unwrap()); }
        else if (name == "sepia") { auto v = parse_generic_color_func(s); if(v.is_err()) return v.unwrap_err(); value = FilterValue::sepia(v.unwrap()); }
        else if (name == "url") {
            auto cbh = s.consume_byte('#');
            if (cbh.is_err()) return FilterValueListParserError::from_error(cbh.unwrap_err());
            auto link = s.consume_bytes([](const Stream&, uint8_t c){ return c != ' ' && c != ')'; });
            if (!link.empty()) value = FilterValue::url_(link);
            else return FilterValueListParserError::invalid_url(s.calc_char_pos_at(start));
        } else {
            return FilterValueListParserError::from_error(Error::UnexpectedData(s.calc_char_pos_at(start)));
        }

        s.skip_spaces();
        auto cb2 = s.consume_byte(')');
        if (cb2.is_err()) return FilterValueListParserError::from_error(cb2.unwrap_err());
        s.skip_spaces();
        return value;
    };

    auto res = parse_next_impl();
    if (res.is_err()) stream.jump_to_end();
    return res;
}

} // namespace svgtypes
