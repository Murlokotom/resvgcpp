// Port of svgtypes/src/enable_background.rs

#pragma once

#include "error.hpp"
#include <string_view>

namespace svgtypes {

struct EnableBackground {
    enum class Kind { Accumulate, New, NewWithRegion };
    Kind kind = Kind::Accumulate;
    double x = 0, y = 0, width = 0, height = 0;

    static EnableBackground accumulate() { return {Kind::Accumulate,0,0,0,0}; }
    static EnableBackground new_() { return {Kind::New,0,0,0,0}; }
    static EnableBackground new_with_region(double x, double y, double w, double h) { return {Kind::NewWithRegion,x,y,w,h}; }
    bool operator==(const EnableBackground&) const = default;
};

Result<EnableBackground> enable_background_from_str(std::string_view text);

} // namespace svgtypes
