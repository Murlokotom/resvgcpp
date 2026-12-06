// Port of svgtypes/src/colors.rs

#pragma once

#include "color.hpp"
#include <optional>
#include <string_view>

namespace svgtypes::colors {

std::optional<Color> from_str(std::string_view name);

} // namespace svgtypes::colors
