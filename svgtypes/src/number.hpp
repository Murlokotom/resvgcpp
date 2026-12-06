// Port of svgtypes/src/number.rs

#pragma once

#include "stream.hpp"
#include <optional>

namespace svgtypes {

struct Number {
    double value = 0.0;
    static Result<Number> from_str(std::string_view text);
};

struct NumberListParser {
    Stream s;
    explicit NumberListParser(std::string_view v) : s(v) {}
    std::optional<Result<double>> next();
};

} // namespace svgtypes