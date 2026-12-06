// Port of resvg/src/filter.rs

#pragma once

#include "usvg/src/tree/mod.hpp"

#include "pixmap.hpp"
#include "../../tiny-skia-path/src/transform.hpp"

namespace resvg::filter {

// Port of resvg/src/filter.rs apply.
void apply(const usvg::Filter& filter, tiny_skia::Transform ts, tiny_skia::Pixmap& source);

} // namespace resvg::filter
