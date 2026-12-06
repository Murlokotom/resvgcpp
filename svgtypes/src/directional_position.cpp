// Port of svgtypes/src/directional_position.rs

#include "directional_position.hpp"
#include "stream.hpp"
#include <string>

namespace svgtypes {

Result<DirectionalPosition> Stream::parse_directional_position() {
    skip_spaces();

    if (starts_with("left")) { advance(4); return DirectionalPosition::Left; }
    if (starts_with("right")) { advance(5); return DirectionalPosition::Right; }
    if (starts_with("top")) { advance(3); return DirectionalPosition::Top; }
    if (starts_with("bottom")) { advance(6); return DirectionalPosition::Bottom; }
    if (starts_with("center")) { advance(6); return DirectionalPosition::Center; }

    return Error::InvalidString(
        {std::string(slice_tail()), "left", "right", "top", "bottom", "center"},
        calc_char_pos()
    );
}

Result<DirectionalPosition> directional_position_from_str(std::string_view text) {
    Stream s(text);
    auto dp = s.parse_directional_position();
    if (dp.is_err()) return dp.unwrap_err();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return dp.unwrap();
}

} // namespace svgtypes
