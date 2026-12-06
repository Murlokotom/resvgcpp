// Port of svgtypes/src/color.rs

//
// Rust source: svgtypes/src/color.rs.
// Original behavior preserved 1:1 where possible.

#include "color.hpp"
#include "stream.hpp"
#include "colors.hpp"
#include <cmath>
#include <algorithm>
#include <cctype>
#include <tuple>

namespace svgtypes {

static inline uint8_t from_hex(uint8_t c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

static inline uint8_t short_hex(uint8_t c) {
    uint8_t h = from_hex(c);
    return (h << 4) | h;
}

static inline uint8_t hex_pair(uint8_t c1, uint8_t c2) {
    uint8_t h1 = from_hex(c1);
    uint8_t h2 = from_hex(c2);
    return (h1 << 4) | h2;
}

// Rust `float as u8` semantics (since 1.45): saturating float->int cast.
// C `static_cast<uint8_t>` on a value >= 256 is UB/truncation instead, so
// clamp to [0, 255] first. Used by all `(expr * 255.0).round() as u8` sites.
static inline uint8_t rust_as_u8(double v) {
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return static_cast<uint8_t>(v);
}

static inline Color new_rgb_f32(float red, float green, float blue) {
    return Color::new_rgb(
        rust_as_u8(std::round(red * 255.0f)),
        rust_as_u8(std::round(green * 255.0f)),
        rust_as_u8(std::round(blue * 255.0f))
    );
}

static float hue_to_rgb(float t1, float t2, float hue) {
    if (hue < 0.0f) hue += 6.0f;
    if (hue >= 6.0f) hue -= 6.0f;

    if (hue < 1.0f) return (t2 - t1) * hue + t1;
    if (hue < 3.0f) return t2;
    if (hue < 4.0f) return (t2 - t1) * (4.0f - hue) + t1;
    return t1;
}

// `hue` is in a 0..6 range, while `saturation` and `lightness` are in a 0..1 range.
// Based on https://www.w3.org/TR/css-color-3/#hsl-color
static std::tuple<float,float,float> hsl_to_rgb_f32(float hue, float saturation, float lightness) {
    float t2;
    if (lightness <= 0.5f) t2 = lightness * (saturation + 1.0f);
    else t2 = lightness + saturation - (lightness * saturation);

    float t1 = lightness * 2.0f - t2;
    float red = hue_to_rgb(t1, t2, hue + 2.0f);
    float green = hue_to_rgb(t1, t2, hue);
    float blue = hue_to_rgb(t1, t2, hue - 2.0f);
    return {red, green, blue};
}

static Color hsl_to_rgb(float hue, float saturation, float lightness) {
    auto [red, green, blue] = hsl_to_rgb_f32(hue, saturation, lightness);
    return new_rgb_f32(red, green, blue);
}

// `hue` is in a 0..6 range, while `white` and `black` are in a 0..1 range.
// Based on https://www.w3.org/TR/css-color-4/#hwb-to-rgb
static Color hwb_to_rgb(float hue, float white, float black) {
    if (white + black >= 1.0f) {
        float gray = white / (white + black);
        return new_rgb_f32(gray, gray, gray);
    } else {
        float factor = 1.0f - white - black;
        auto [red, green, blue] = hsl_to_rgb_f32(hue, 1.0f, 0.5f);
        red = red * factor + white;
        green = green * factor + white;
        blue = blue * factor + white;
        return new_rgb_f32(red, green, blue);
    }
}

static inline double f64_bound(double minv, double val, double maxv) {
    if (val < minv) return minv;
    if (val > maxv) return maxv;
    return val;
}

static std::string to_ascii_lower(std::string_view s) {
    std::string r(s);
    for (char& c : r) c = (char)std::tolower((unsigned char)c);
    return r;
}

Result<Color> Stream::parse_color() {
    skip_spaces();

    Color color{0,0,0,255};

    auto cb = curr_byte();
    if (cb.is_err()) return cb.unwrap_err();

    if (cb.unwrap() == '#') {
        advance(1);
        auto hex = consume_bytes([](const Stream&, uint8_t c){ return ByteExt::is_hex_digit(c); });
        // get hex string from source
        // consume_bytes returns slice_back from start before skip
        // but we need to know len; hex is the slice
        size_t len = hex.size();

        auto get_u8 = [&](size_t idx) -> uint8_t {
            // safety: checked
            return (uint8_t)hex[idx];
        };

        if (len == 6) {
            // RRGGBB
            color.red   = hex_pair(get_u8(0), get_u8(1));
            color.green = hex_pair(get_u8(2), get_u8(3));
            color.blue  = hex_pair(get_u8(4), get_u8(5));
        } else if (len == 8) {
            // RRGGBBAA
            color.red   = hex_pair(get_u8(0), get_u8(1));
            color.green = hex_pair(get_u8(2), get_u8(3));
            color.blue  = hex_pair(get_u8(4), get_u8(5));
            color.alpha = hex_pair(get_u8(6), get_u8(7));
        } else if (len == 3) {
            // RGB
            color.red   = short_hex(get_u8(0));
            color.green = short_hex(get_u8(1));
            color.blue  = short_hex(get_u8(2));
        } else if (len == 4) {
            // RGBA
            color.red   = short_hex(get_u8(0));
            color.green = short_hex(get_u8(1));
            color.blue  = short_hex(get_u8(2));
            color.alpha = short_hex(get_u8(3));
        } else {
            return Error::InvalidValue();
        }
    } else {
        // TODO: remove allocation
        auto name_sv = consume_ascii_ident();
        std::string name = to_ascii_lower(name_sv);
        if (name == "rgb" || name == "rgba") {
            auto cb2 = consume_byte('(');
            if (cb2.is_err()) return cb2.unwrap_err();

            bool is_percent = false;
            auto value = parse_number();
            if (value.is_err()) return value.unwrap_err();
            if (starts_with("%")) {
                advance(1);
                is_percent = true;
            }
            skip_spaces();
            parse_list_separator();

            if (is_percent) {
                // The division and multiply are explicitly not collapsed, to ensure the red
                // component has the same rounding behavior as the green and blue components.
                color.red = rust_as_u8(std::round((value.unwrap() / 100.0) * 255.0));
                auto g = parse_list_number_or_percent();
                if (g.is_err()) return g.unwrap_err();
                color.green = rust_as_u8(std::round(g.unwrap() * 255.0));
                auto b = parse_list_number_or_percent();
                if (b.is_err()) return b.unwrap_err();
                color.blue = rust_as_u8(std::round(b.unwrap() * 255.0));
            } else {
                color.red = rust_as_u8(std::round(value.unwrap()));
                auto g = parse_list_number();
                if (g.is_err()) return g.unwrap_err();
                color.green = rust_as_u8(std::round(g.unwrap()));
                auto b = parse_list_number();
                if (b.is_err()) return b.unwrap_err();
                color.blue = rust_as_u8(std::round(b.unwrap()));
            }

            skip_spaces();
            if (!starts_with(")")) {
                if (is_curr_byte_eq('/')) {
                    advance(1);
                    skip_spaces();
                }
                // Rust: alpha in rgb()/rgba() is parsed via
                // parse_list_number() — percentage values are NOT allowed
                // (see svgtypes test rgba_with_percent_alpha).
                auto a = parse_list_number();
                if (a.is_err()) return a.unwrap_err();
                color.alpha = rust_as_u8(std::round(a.unwrap() * 255.0));
            }

            skip_spaces();
            auto cb3 = consume_byte(')');
            if (cb3.is_err()) return cb3.unwrap_err();
        } else if (name == "hsl" || name == "hsla") {
            auto cb2 = consume_byte('(');
            if (cb2.is_err()) return cb2.unwrap_err();

            auto angle = parse_angle();
            if (angle.is_err()) return angle.unwrap_err();
            double hue = angle.unwrap().to_degrees();
            hue = std::fmod(std::fmod(hue, 360.0) + 360.0, 360.0);

            skip_spaces();
            parse_list_separator();

            auto sat = parse_list_number_or_percent();
            if (sat.is_err()) return sat.unwrap_err();
            double saturation = f64_bound(0.0, sat.unwrap(), 1.0);

            auto lig = parse_list_number_or_percent();
            if (lig.is_err()) return lig.unwrap_err();
            double lightness = f64_bound(0.0, lig.unwrap(), 1.0);

            color = hsl_to_rgb((float)(hue / 60.0), (float)saturation, (float)lightness);

            skip_spaces();
            if (!starts_with(")")) {
                if (is_curr_byte_eq('/')) {
                    advance(1);
                    skip_spaces();
                }
                auto a = parse_list_number_or_percent();
                if (a.is_err()) return a.unwrap_err();
                color.alpha = rust_as_u8(std::round(a.unwrap() * 255.0));
            }

            skip_spaces();
            auto cb3 = consume_byte(')');
            if (cb3.is_err()) return cb3.unwrap_err();
        } else if (name == "hwb") {
            auto cb2 = consume_byte('(');
            if (cb2.is_err()) return cb2.unwrap_err();

            auto angle = parse_angle();
            if (angle.is_err()) return angle.unwrap_err();
            double hue = angle.unwrap().to_degrees();
            hue = std::fmod(std::fmod(hue, 360.0) + 360.0, 360.0);

            // parse_hwb_component
            auto parse_hwb_component = [&]() -> Result<double> {
                auto n = parse_number();
                if (n.is_err()) return n.unwrap_err();
                if (starts_with("%")) advance(1);
                return n.unwrap() / 100.0;
            };

            auto w = parse_hwb_component();
            if (w.is_err()) return w.unwrap_err();
            double white = f64_bound(0.0, w.unwrap(), 1.0);
            auto bk = parse_hwb_component();
            if (bk.is_err()) return bk.unwrap_err();
            double black = f64_bound(0.0, bk.unwrap(), 1.0);

            color = hwb_to_rgb((float)(hue / 60.0), (float)white, (float)black);

            skip_spaces();
            if (is_curr_byte_eq('/')) {
                advance(1);
                auto a = parse_number_or_percent();
                if (a.is_err()) return a.unwrap_err();
                color.alpha = rust_as_u8(std::round(a.unwrap() * 255.0));
            }

            skip_spaces();
            auto cb3 = consume_byte(')');
            if (cb3.is_err()) return cb3.unwrap_err();
        } else {
            auto c = colors::from_str(name);
            if (c.has_value()) {
                color = *c;
            } else {
                return Error::InvalidValue();
            }
        }
    }

    return color;
}

Result<Color> parse_color(Stream& s) { return s.parse_color(); }

std::optional<Color> Stream::try_parse_color() {
    Stream backup = *this;
    auto c = parse_color();
    if (c.is_ok()) return c.unwrap();
    *this = backup;
    return std::nullopt;
}

Result<Color> color_from_str(std::string_view text) {
    Stream s(text);
    auto c = s.parse_color();
    if (c.is_err()) return c.unwrap_err();
    s.skip_spaces();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return c.unwrap();
}

} // namespace svgtypes
