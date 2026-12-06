// Port of usvg/src/parser/marker.rs

#pragma once

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::marker {

// Port of marker.rs marker::is_valid.
bool is_valid(const svgtree::Node& node);

// Port of marker.rs marker::convert.
void convert(const svgtree::Node& node, const tiny_skia_path::Path& path,
             const converter::State& state, converter::Cache& cache, Group& parent);

} // namespace usvg::parser::marker
