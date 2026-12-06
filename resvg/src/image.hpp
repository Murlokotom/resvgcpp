// Port of resvg/src/image.rs

#pragma once

#include "usvg/src/tree/mod.hpp"

#include "pixmap.hpp"
#include "../../tiny-skia-path/src/transform.hpp"

namespace resvg::image {

// Port of resvg/src/image.rs render.
void render(const usvg::Image& image, tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of resvg/src/image.rs render_inner.
void render_inner(const usvg::ImageKind& image_kind, tiny_skia::Transform transform,
                  usvg::ImageRendering rendering_mode, tiny_skia::PixmapMut& pixmap);

} // namespace resvg::image
