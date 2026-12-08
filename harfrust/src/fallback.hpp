// Port of harfrust-0.16.1/src/fallback.rs
//
// A font with no GPOS still has to place its marks somehow, and HarfBuzz has
// always done it here: each mark is moved over its base by comparing the two
// boxes, with a small table that turns a Unicode combining class into the
// direction the mark should hang. The same pass also fixes up the Unicode
// spaces the font lacks (an em space becomes an em of advance, a figure space
// becomes a digit's width) and the marks whose class Unicode got wrong for the
// script they belong to.

#pragma once

#include <cstdint>
#include <optional>

#include "buffer.hpp"
#include "direction.hpp"
#include "scale.hpp"
#include "script.hpp"
#include "shaper_font.hpp"

namespace harfrust::fallback {

/// Port of `recategorize_marks`: rewrites the modified combining class of every
/// non-spacing mark into the class the fallback positioner expects.
void recategorize_marks(Buffer& buffer);

/// Port of `position_marks`.
///
/// Rust's `FallbackShapeContext` holds the plan; the only fields it reads are
/// `direction` and `script`, so the port takes those instead.
void position_marks(const ShaperFont& font, Buffer& buffer, Direction direction,
                    std::optional<Script> script, bool adjust_offsets_when_zeroing);

/// Port of `fallback_spaces`.
void fallback_spaces(const ShaperFont& font, Buffer& buffer);

/// Port of `fallback_kern`: upstream is a stub (deprecated in HarfBuzz), so it
/// stays one here rather than pretending to kern.
void fallback_kern(Buffer& buffer);

} // namespace harfrust::fallback
