// Port of usvg/src/parser/clippath.rs

#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::clippath {

// Port of clippath.rs convert.
// `object_bbox` mirrors the Rust `&dyn Fn() -> Option<NonZeroRect>` closure.
std::shared_ptr<ClipPath> convert(
    const svgtree::Node& node, const converter::State& state,
    const std::function<std::optional<tiny_skia_path::NonZeroRect>()>& object_bbox,
    converter::Cache& cache);

} // namespace usvg::parser::clippath
