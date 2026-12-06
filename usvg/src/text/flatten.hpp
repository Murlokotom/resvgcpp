// Port of usvg/src/text/flatten.rs
//
// Turns the positioned glyphs of a laid-out `Text` into drawable nodes: one
// `Path` per run of consecutive outline glyphs, plus decorative paths and the
// (not yet supported) COLR/SVG/bitmap glyph branches.
#pragma once

#include <optional>
#include <utility>

#include "tree/geom.hpp"
#include "tree/mod.hpp"
#include "text/layout.hpp"
#include "tree/text.hpp"

namespace usvg::text {

class FontCache;

/// Port of `flatten`: builds the `Group` of glyph and decoration nodes, and
/// reports its stroke bounding box.
std::optional<std::pair<Group, tiny_skia_path::NonZeroRect>> flatten(Text& text,
                                                                    FontCache& fonts);

} // namespace usvg::text
