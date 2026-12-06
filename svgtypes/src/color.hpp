// Port of svgtypes/src/color.rs

#pragma once

#include "error.hpp"
#include <cstdint>
#include <string_view>

namespace svgtypes {

struct Stream;

struct Color {
    uint8_t red = 0;
    uint8_t green = 0;
    uint8_t blue = 0;
    uint8_t alpha = 255;

    static Color new_rgb(uint8_t r, uint8_t g, uint8_t b) { return {r,g,b,255}; }
    static Color new_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { return {r,g,b,a}; }
    static Color black() { return {0,0,0,255}; }
    static Color white() { return {255,255,255,255}; }
    static Color gray() { return {128,128,128,255}; }
    static Color red_() { return {255,0,0,255}; }
    static Color green_() { return {0,128,0,255}; }
    static Color blue_() { return {0,0,255,255}; }
    bool operator==(const Color&) const = default;
};

Result<Color> color_from_str(std::string_view text);
Result<Color> parse_color(Stream& s);

} // namespace svgtypes