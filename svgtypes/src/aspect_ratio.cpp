// Port of svgtypes/src/aspect_ratio.rs

#include "aspect_ratio.hpp"
#include "stream.hpp"

namespace svgtypes {

Result<AspectRatio> aspect_ratio_from_str(std::string_view text) {
    Stream s(text);

    s.skip_spaces();

    bool defer = s.starts_with("defer");
    if (defer) {
        s.advance(5);
        auto cb = s.consume_byte(' ');
        if (cb.is_err()) return cb.unwrap_err();
        s.skip_spaces();
    }

    size_t start = s.pos();
    auto align_sv = s.consume_ascii_ident();
    Align align = Align::XMidYMid;
    if (align_sv == "none") align = Align::None;
    else if (align_sv == "xMinYMin") align = Align::XMinYMin;
    else if (align_sv == "xMidYMin") align = Align::XMidYMin;
    else if (align_sv == "xMaxYMin") align = Align::XMaxYMin;
    else if (align_sv == "xMinYMid") align = Align::XMinYMid;
    else if (align_sv == "xMidYMid") align = Align::XMidYMid;
    else if (align_sv == "xMaxYMid") align = Align::XMaxYMid;
    else if (align_sv == "xMinYMax") align = Align::XMinYMax;
    else if (align_sv == "xMidYMax") align = Align::XMidYMax;
    else if (align_sv == "xMaxYMax") align = Align::XMaxYMax;
    else return Error::UnexpectedData(s.calc_char_pos_at(start));

    s.skip_spaces();

    bool slice = false;
    if (!s.at_end()) {
        size_t start2 = s.pos();
        auto v = s.consume_ascii_ident();
        if (v == "meet") { /* no-op */ }
        else if (v == "slice") slice = true;
        else if (v.empty()) { /* no-op */ }
        else return Error::UnexpectedData(s.calc_char_pos_at(start2));
    }

    return AspectRatio{defer, align, slice};
}

} // namespace svgtypes
