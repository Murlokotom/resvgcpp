// Port of svgtypes/src/points.rs

#pragma once

#include <optional>
#include <string_view>
#include <utility>
#include "stream.hpp"

namespace svgtypes {

struct PointsParser {
    Stream s;
    explicit PointsParser(std::string_view v) : s(v) {}
    std::optional<std::pair<double,double>> next();
};

} // namespace svgtypes
