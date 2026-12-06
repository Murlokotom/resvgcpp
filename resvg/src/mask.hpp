// Port of resvg/src/mask.rs

#pragma once

#include "usvg/src/tree/mod.hpp"

#include "pixmap.hpp"
#include "../../tiny-skia-path/src/transform.hpp"

namespace resvg {
struct Context; // defined in render.hpp
}

namespace resvg::mask {

// Port of resvg/src/mask.rs apply.
void apply(const usvg::Mask& mask, const Context& ctx, tiny_skia::Transform transform,
           tiny_skia::Pixmap& pixmap);

} // namespace resvg::mask
