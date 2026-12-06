// Port of resvg/src/clip.rs

#pragma once

#include "usvg/src/tree/mod.hpp"

#include "pixmap.hpp"
#include "../../tiny-skia-path/src/transform.hpp"

namespace resvg::clip {

// Port of resvg/src/clip.rs apply.
void apply(const usvg::ClipPath& clip, tiny_skia::Transform transform, tiny_skia::Pixmap& pixmap);

} // namespace resvg::clip
