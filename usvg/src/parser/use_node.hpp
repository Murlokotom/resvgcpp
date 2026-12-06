// Port of usvg/src/parser/use_node.rs

#pragma once

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::use_node {

// Port of use_node.rs convert (the `use` element conversion).
void convert(const svgtree::Node& node, const converter::State& state,
             converter::Cache& cache, Group& parent);

// Port of use_node.rs convert_svg (nested `svg` element handling).
void convert_svg(const svgtree::Node& node, const converter::State& state,
                 converter::Cache& cache, Group& parent);

} // namespace usvg::parser::use_node
