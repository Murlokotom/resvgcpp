// Port of svgtypes/src/aspect_ratio.rs

#pragma once

#include "error.hpp"
#include <string_view>

namespace svgtypes {

enum class Align {
    None,
    XMinYMin,
    XMidYMin,
    XMaxYMin,
    XMinYMid,
    XMidYMid,
    XMaxYMid,
    XMinYMax,
    XMidYMax,
    XMaxYMax,
};

struct AspectRatio {
    bool defer = false;
    Align align = Align::XMidYMid;
    bool slice = false;

    bool operator==(const AspectRatio&) const = default;
};

Result<AspectRatio> aspect_ratio_from_str(std::string_view text);

} // namespace svgtypes
