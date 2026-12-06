#pragma once

#include <optional>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::style {

// Port of usvg/src/parser/style.rs.

std::optional<usvg::Fill> resolve_fill(const svgtree::Node& node, bool has_bbox,
                                       const converter::State& state, converter::Cache& cache);

std::optional<usvg::Stroke> resolve_stroke(const svgtree::Node& node, bool has_bbox,
                                           const converter::State& state, converter::Cache& cache);

// Prepare the 'stroke-dasharray' according to:
// https://www.w3.org/TR/SVG11/painting.html#StrokeDasharrayProperty
std::optional<std::vector<float>> conv_dasharray(const svgtree::Node& node,
                                                 const converter::State& state);

void calibrate_path_dashes(const svgtree::Node& node, const tiny_skia_path::Path& path,
                           usvg::Stroke& stroke);

// Port of converter.rs SvgNode::resolve_length / resolve_valid_length
// (C++ deviation: free functions here, SvgNode methods in Rust; exposed for marker.cpp).
float resolve_length(const svgtree::Node& node, svgtree::AId aid, const converter::State& state,
                     float def);

std::optional<tiny_skia_path::NonZeroPositiveF32> resolve_valid_length(
    const svgtree::Node& node, svgtree::AId aid, const converter::State& state, float def);

} // namespace usvg::parser::style
