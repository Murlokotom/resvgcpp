// Port of svgtypes/src/viewbox.rs

#include "viewbox.hpp"
#include "stream.hpp"

namespace svgtypes {

std::variant<ViewBox, ViewBoxError> viewbox_from_str(std::string_view text) {
    Stream s(text);

    auto x = s.parse_list_number();
    if (x.is_err()) return ViewBoxError::InvalidNumber;
    auto y = s.parse_list_number();
    if (y.is_err()) return ViewBoxError::InvalidNumber;
    auto w = s.parse_list_number();
    if (w.is_err()) return ViewBoxError::InvalidNumber;
    auto h = s.parse_list_number();
    if (h.is_err()) return ViewBoxError::InvalidNumber;

    if (w.unwrap() <= 0.0 || h.unwrap() <= 0.0) {
        return ViewBoxError::InvalidSize;
    }

    return ViewBox::new_(x.unwrap(), y.unwrap(), w.unwrap(), h.unwrap());
}

} // namespace svgtypes
