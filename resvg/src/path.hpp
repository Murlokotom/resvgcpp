// Port of resvg/src/path.rs

#pragma once

#include <optional>

#include "usvg/src/tree/mod.hpp"

#include "pixmap.hpp"
#include "../../tiny-skia-path/src/transform.hpp"
#include "blend_mode.hpp"
#include "resvg/src/render.hpp"

namespace resvg::path {

// Port of resvg/src/path.rs render.
void render(const usvg::Path& path, tiny_skia::BlendMode blend_mode, const Context& ctx,
            tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of resvg/src/path.rs fill_path.
// Returns true on success (Rust: Option<()>).
bool fill_path(const usvg::Path& path, tiny_skia::BlendMode blend_mode, const Context& ctx,
               tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of resvg/src/path.rs stroke_path.
bool stroke_path(const usvg::Path& path, tiny_skia::BlendMode blend_mode, const Context& ctx,
                 tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

} // namespace resvg::path
