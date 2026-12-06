// Port of svgtypes/src/viewbox.rs

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

namespace svgtypes {

enum class ViewBoxError {
    InvalidNumber,
    InvalidSize,
};

inline std::string to_string(ViewBoxError e) {
    switch (e) {
        case ViewBoxError::InvalidNumber: return "viewBox contains an invalid number";
        case ViewBoxError::InvalidSize: return "viewBox has a negative or zero size";
    }
    return "a viewBox parsing error";
}

struct ViewBox {
    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;

    static ViewBox new_(double x, double y, double w, double h) { return {x,y,w,h}; }
    bool operator==(const ViewBox&) const = default;
};

std::variant<ViewBox, ViewBoxError> viewbox_from_str(std::string_view text);

} // namespace svgtypes
