#pragma once

#include <optional>
#include <string>
#include <vector>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "svgtypes/src/length.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::paint_server {

// Port of usvg/src/parser/paint_server.rs.

struct ServerOrColor {
    // ServerOrColor::Server(Paint) | ServerOrColor::Color { color, opacity }
    enum class Kind { Server, Color } kind = Kind::Server;
    usvg::Paint server{};      // valid when kind == Server
    usvg::Color color{};       // valid when kind == Color
    usvg::Opacity opacity = usvg::Opacity::one();
};

std::optional<ServerOrColor> convert(const svgtree::Node& node, const converter::State& state,
                                     converter::Cache& cache);

usvg::ColorInterpolation convert_color_interpolation(const svgtree::Node& node);

usvg::Units convert_units(const svgtree::Node& node, svgtree::AId name, usvg::Units def);

float resolve_number(const svgtree::Node& node, svgtree::AId name, usvg::Units units,
                     const converter::State& state, svgtypes::Length def);

// Update paints servers by doing the following:
// 1. Replace context fills/strokes that are linked to a use node with their actual values.
// 2. Convert all object units to UserSpaceOnUse.
void update_paint_servers(usvg::Group& group, usvg::Transform context_transform,
                          std::optional<usvg::Rect> context_bbox,
                          std::optional<usvg::Rect> text_bbox, converter::Cache& cache);

bool process_paint(usvg::Paint& paint, bool has_context, usvg::Transform context_transform,
                   std::optional<usvg::Rect> context_bbox, usvg::Transform path_transform,
                   std::optional<usvg::Rect> bbox, converter::Cache& cache);

// Port of tree/mod.rs Paint::units()/content_units() helpers.
usvg::Units paint_units(const usvg::Paint& paint);
usvg::Units paint_content_units(const usvg::Paint& paint);

} // namespace usvg::parser::paint_server
