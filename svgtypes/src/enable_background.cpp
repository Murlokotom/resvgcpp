// Port of svgtypes/src/enable_background.rs

#include "enable_background.hpp"
#include "stream.hpp"

namespace svgtypes {

Result<EnableBackground> enable_background_from_str(std::string_view text) {
    Stream s(text);
    s.skip_spaces();
    if (s.starts_with("accumulate")) {
        s.advance(10);
        s.skip_spaces();
        if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
        return EnableBackground::accumulate();
    } else if (s.starts_with("new")) {
        s.advance(3);
        s.skip_spaces();
        if (s.at_end()) return EnableBackground::new_();

        auto x = s.parse_list_number(); if (x.is_err()) return x.unwrap_err();
        auto y = s.parse_list_number(); if (y.is_err()) return y.unwrap_err();
        auto width = s.parse_list_number(); if (width.is_err()) return width.unwrap_err();
        auto height = s.parse_list_number(); if (height.is_err()) return height.unwrap_err();

        s.skip_spaces();
        if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());

        if (!(width.unwrap() > 0.0 && height.unwrap() > 0.0)) return Error::InvalidValue();

        return EnableBackground::new_with_region(x.unwrap(), y.unwrap(), width.unwrap(), height.unwrap());
    } else {
        return Error::InvalidValue();
    }
}

} // namespace svgtypes
