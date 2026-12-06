// Port of svgtypes/src/length.rs

#pragma once

#include "error.hpp"
#include <memory>
#include <string_view>
#include <optional>

namespace svgtypes {

struct Stream;

enum class LengthUnit {
    None, Em, Ex, Px, In, Cm, Mm, Pt, Pc, Percent,
};

struct Length {
    double number = 0.0;
    LengthUnit unit = LengthUnit::None;

    static Length new_(double number, LengthUnit unit) { return {number, unit}; }
    static Length new_number(double number) { return {number, LengthUnit::None}; }
    static Length zero() { return {0.0, LengthUnit::None}; }

    bool operator==(const Length&) const = default;
};

Result<Length> parse_length(Stream& s);
Result<Length> parse_list_length(Stream& s);
Result<Length> length_from_str(std::string_view text);

struct LengthListParser {
    std::unique_ptr<Stream> s;
    explicit LengthListParser(std::string_view v);
    ~LengthListParser();
    LengthListParser(LengthListParser&&) noexcept;
    LengthListParser& operator=(LengthListParser&&) noexcept;
    std::optional<Result<Length>> next();
};

} // namespace svgtypes