#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "length.hpp"
#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"

namespace usvg::parser::units {

// Port of usvg/src/parser/units.rs.

float convert_length(svgtypes::Length length, const svgtree::Node& node, svgtree::AId aid,
                     usvg::Units object_units, const converter::State& state);

float convert_user_length(svgtypes::Length length, const svgtree::Node& node, svgtree::AId aid,
                          const converter::State& state);

std::optional<std::vector<float>> convert_list(const svgtree::Node& node, svgtree::AId aid,
                                               const converter::State& state);

float convert_percent(float number, float base);

float resolve_font_size(const svgtree::Node& node, const converter::State& state);

float convert_named_font_size(std::string_view name, float parent_font_size);

} // namespace usvg::parser::units
