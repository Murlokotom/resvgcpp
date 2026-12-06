// Port of usvg/src/parser/mask.rs

#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::mask {

// Port of mask.rs convert.
// `object_bbox` mirrors the Rust `&dyn Fn() -> Option<NonZeroRect>` closure.
std::shared_ptr<Mask> convert(
    const svgtree::Node& node, const converter::State& state,
    const std::function<std::optional<NonZeroRect>()>& object_bbox, converter::Cache& cache);

} // namespace usvg::parser::mask
