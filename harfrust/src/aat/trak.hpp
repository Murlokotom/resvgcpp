// Port of the `trak` application half of harfrust-0.16.1/src/aat/trak.rs
//
// `aat::layout::track` is the entry point the shaping pipeline calls; it forwards
// to `trak::apply`, which is why the declaration lives here.

#pragma once

#include <optional>

#include "buffer.hpp"
#include "plan.hpp"
#include "scale.hpp"
#include "shaper_font.hpp"

namespace harfrust::aat {

/// Port of `trak::apply`, called as `aat::layout::track` upstream.
///
/// Applies per-size tracking from the `trak` table: one advance adjustment per
/// grapheme cluster, at the requested point size (or CoreText's 12pt fallback).
void apply_trak(const ShapePlan& plan, const LayoutData& layout, Scale scale,
                std::optional<float> point_size, Buffer& buffer);

} // namespace harfrust::aat
