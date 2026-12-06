// Port of svgtypes/src/filter_functions.rs

#pragma once

#include "error.hpp"
#include "angle.hpp"
#include "color.hpp"
#include "length.hpp"
#include "stream.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace svgtypes {

struct FilterValue {
    struct DropShadow {
        std::optional<Color> color; // currentColor resolved as nullopt
        Length dx;
        Length dy;
        Length std_dev;
        bool operator==(const DropShadow&) const = default;
    };

    enum class Kind {
        Blur, DropShadow, Brightness, Contrast, Grayscale, HueRotate,
        Invert, Opacity, Saturate, Sepia, Url,
    };

    Kind kind = Kind::Blur;
    Length blur{};
    DropShadow drop_shadow{};
    double number = 0.0; // brightness/contrast/grayscale/invert/opacity/saturate/sepia
    Angle angle{}; // hue_rotate
    std::string_view url{}; // url(#id) - id slice

    static FilterValue blur_(Length v) { FilterValue f; f.kind=Kind::Blur; f.blur=v; return f; }
    static FilterValue drop_shadow_(std::optional<Color> color, Length dx, Length dy, Length std_dev) {
        FilterValue f; f.kind=Kind::DropShadow; f.drop_shadow={std::move(color),dx,dy,std_dev}; return f;
    }
    static FilterValue brightness(double v) { FilterValue f; f.kind=Kind::Brightness; f.number=v; return f; }
    static FilterValue contrast(double v) { FilterValue f; f.kind=Kind::Contrast; f.number=v; return f; }
    static FilterValue grayscale(double v) { FilterValue f; f.kind=Kind::Grayscale; f.number=v; return f; }
    static FilterValue hue_rotate(Angle v) { FilterValue f; f.kind=Kind::HueRotate; f.angle=v; return f; }
    static FilterValue invert(double v) { FilterValue f; f.kind=Kind::Invert; f.number=v; return f; }
    static FilterValue opacity(double v) { FilterValue f; f.kind=Kind::Opacity; f.number=v; return f; }
    static FilterValue saturate(double v) { FilterValue f; f.kind=Kind::Saturate; f.number=v; return f; }
    static FilterValue sepia(double v) { FilterValue f; f.kind=Kind::Sepia; f.number=v; return f; }
    static FilterValue url_(std::string_view v) { FilterValue f; f.kind=Kind::Url; f.url=v; return f; }

    bool operator==(const FilterValue&) const = default;
};

struct FilterValueListParserError {
    enum class Kind { PercentageValue, NegativeValue, InvalidAngle, MissingDropShadowOffset, InvalidUrl, StreamError };
    Kind kind = Kind::StreamError;
    size_t pos = 0;
    Error stream_error = Error::UnexpectedEndOfStream();

    static FilterValueListParserError percentage(size_t pos) { return {Kind::PercentageValue, pos, {}}; }
    static FilterValueListParserError negative(size_t pos) { return {Kind::NegativeValue, pos, {}}; }
    static FilterValueListParserError invalid_angle(size_t pos) { return {Kind::InvalidAngle, pos, {}}; }
    static FilterValueListParserError missing_drop_shadow_offset(size_t pos) { return {Kind::MissingDropShadowOffset, pos, {}}; }
    static FilterValueListParserError invalid_url(size_t pos) { return {Kind::InvalidUrl, pos, {}}; }
    static FilterValueListParserError from_error(const Error& e) { return {Kind::StreamError, 0, e}; }

    bool operator==(const FilterValueListParserError&) const = default;
};

std::string to_string(const FilterValueListParserError& e);
inline std::ostream& operator<<(std::ostream& os, const FilterValueListParserError& e) { return os << to_string(e); }

struct FilterValueListParser {
    Stream stream;
    explicit FilterValueListParser(std::string_view text) : stream(text) {}
    std::optional<Result<FilterValue, FilterValueListParserError>> next();
};

} // namespace svgtypes
