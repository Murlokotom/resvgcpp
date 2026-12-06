// Port of usvg/src/parser/filter.rs

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/filter.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::filter {

// Port of filter.rs convert.
// `object_bbox` mirrors the Rust `Option<NonZeroRect>` parameter.
// An empty optional means the Rust `Err(())`: the whole element must be ignored.
std::optional<std::vector<std::shared_ptr<Filter>>> convert(
    const svgtree::Node& node, const converter::State& state,
    std::optional<NonZeroRect> object_bbox, converter::Cache& cache);

} // namespace usvg::parser::filter
