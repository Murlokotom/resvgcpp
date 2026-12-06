// Port of resvg/src/render.rs

#pragma once

#include <cstdint>
#include <optional>

#include "usvg/src/tree/mod.hpp"

#include "pixmap.hpp"
#include "geom.hpp"
#include "blend_mode.hpp"
#include "../../tiny-skia-path/src/transform.hpp"

namespace resvg {

// Port of resvg/src/render.rs Context.
struct Context {
    tiny_skia::IntRect max_bbox;
    tiny_skia::IntRect needed_bbox;
};

// Port of resvg/src/render.rs render_nodes.
void render_nodes(const usvg::Group& parent, const Context& ctx,
                  tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of resvg/src/render.rs render_node.
void render_node(const usvg::Node& node, const Context& ctx,
                 tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of resvg/src/render.rs convert_blend_mode.
tiny_skia::BlendMode convert_blend_mode(usvg::BlendMode mode);

// Port of resvg/src/lib.rs render: renders a tree onto the pixmap.
void render(const usvg::Tree& tree, tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of resvg/src/lib.rs render_node: renders a single node onto the pixmap.
// Returns false when the node has a zero size (no abs layer bounding box).
bool render_node(const usvg::Node& node, tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

} // namespace resvg
