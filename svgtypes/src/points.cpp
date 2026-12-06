// Port of svgtypes/src/points.rs

#include "points.hpp"

namespace svgtypes {

std::optional<std::pair<double,double>> PointsParser::next() {
    if (s.at_end()) return std::nullopt;
    auto x = s.parse_list_number();
    if (x.is_err()) return std::nullopt;
    auto y = s.parse_list_number();
    if (y.is_err()) return std::nullopt;
    return std::make_pair(x.unwrap(), y.unwrap());
}

} // namespace svgtypes
