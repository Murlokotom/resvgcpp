// Port of svgtypes/src/length.rs

#include "length.hpp"
#include "stream.hpp"

namespace svgtypes {

Result<Length> Stream::parse_length() {
    skip_spaces();

    auto n = parse_number();
    if (n.is_err()) return n.unwrap_err();
    double num = n.unwrap();

    if (at_end()) return Length::new_(num, LengthUnit::None);

    LengthUnit u = LengthUnit::None;
    if (starts_with("%"))      u = LengthUnit::Percent;
    else if (starts_with("em")) u = LengthUnit::Em;
    else if (starts_with("ex")) u = LengthUnit::Ex;
    else if (starts_with("px")) u = LengthUnit::Px;
    else if (starts_with("in")) u = LengthUnit::In;
    else if (starts_with("cm")) u = LengthUnit::Cm;
    else if (starts_with("mm")) u = LengthUnit::Mm;
    else if (starts_with("pt")) u = LengthUnit::Pt;
    else if (starts_with("pc")) u = LengthUnit::Pc;
    else u = LengthUnit::None;

    switch (u) {
        case LengthUnit::Percent: advance(1); break;
        case LengthUnit::None: break;
        default: advance(2); break;
    }

    return Length::new_(num, u);
}

Result<Length> Stream::parse_list_length() {
    if (at_end()) return Error::UnexpectedEndOfStream();
    auto l = parse_length();
    if (l.is_err()) return l.unwrap_err();
    skip_spaces();
    parse_list_separator();
    return l.unwrap();
}

Result<Length> parse_length(Stream& s) { return s.parse_length(); }
Result<Length> parse_list_length(Stream& s) { return s.parse_list_length(); }

Result<Length> length_from_str(std::string_view text) {
    Stream s(text);
    auto l = s.parse_length();
    if (l.is_err()) return l.unwrap_err();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return Length::new_(l.unwrap().number, l.unwrap().unit);
}

LengthListParser::LengthListParser(std::string_view v) : s(std::make_unique<Stream>(v)) {}
LengthListParser::~LengthListParser() = default;
LengthListParser::LengthListParser(LengthListParser&&) noexcept = default;
LengthListParser& LengthListParser::operator=(LengthListParser&&) noexcept = default;

std::optional<Result<Length>> LengthListParser::next() {
    if (s->at_end()) return std::nullopt;
    auto v = s->parse_list_length();
    if (v.is_err()) s->jump_to_end();
    return v;
}

} // namespace svgtypes