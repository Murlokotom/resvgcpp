// Port of resvg/crates/resvg/src/geom.rs (declaration).

#pragma once

#include <optional>

#include "tiny-skia-path/src/rect.hpp"

namespace resvg::geom {

/// Port of `fit_to_rect`: `r` clamped to `bounds`.
[[nodiscard]] std::optional<tiny_skia_path::IntRect> fit_to_rect(
    const tiny_skia_path::IntRect& r, const tiny_skia_path::IntRect& bounds);

} // namespace resvg::geom
