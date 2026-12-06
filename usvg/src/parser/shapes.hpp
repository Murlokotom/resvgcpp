#pragma once

#include <memory>
#include <optional>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tiny-skia-path/src/path.hpp"

namespace usvg::parser::shapes {

// Port of usvg/src/parser/shapes.rs.

std::shared_ptr<tiny_skia_path::Path> convert(const svgtree::Node& node, const converter::State& state);

std::shared_ptr<tiny_skia_path::Path> convert_path(const svgtree::Node& node);

std::shared_ptr<tiny_skia_path::Path> convert_path_data(std::string_view value);

std::optional<float> author_path_length(const svgtree::Node& node);

double path_length(const tiny_skia_path::Path& path);

} // namespace usvg::parser::shapes
