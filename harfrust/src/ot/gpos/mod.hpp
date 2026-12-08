// Port of harfrust-0.16.1/src/ot/gpos/mod.rs (the positioning stages).
//
// GPOS records attachments as chains: a mark or cursive child stores an offset
// relative to its parent plus a signed index to that parent. This file turns
// those chains into final absolute offsets, which is what the renderer reads.
//
// The order matters and is HarfBuzz's: `position_start` clears the attachment
// fields before any lookup runs, and `position_finish_offsets` walks the buffer
// in the direction of the text so that a parent is always adjusted before its
// children.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "buffer.hpp"
#include "direction.hpp"

namespace harfrust::ot {

/// Port of `attach_type`.
namespace attach_type {
inline constexpr uint8_t MARK = 1;
inline constexpr uint8_t CURSIVE = 2;
} // namespace attach_type

/// Port of `position_start`: clears every glyph's attachment fields.
void position_start(Buffer& buffer);

/// Port of `advance_sums`: running totals of the advances, entry `k` the sum
/// over `pos[..k]`.
///
/// A mark can sit up to `i16::MAX` glyphs from its base, so summing the advances
/// between them once per mark is quadratic in a run of marks. Propagation never
/// changes advances, so the totals stay valid throughout. Cursive-only buffers
/// return an empty vector, because cursive attachments do not use the totals.
[[nodiscard]] std::vector<std::pair<int64_t, int64_t>> advance_sums(
    const std::vector<GlyphPosition>& pos);

/// Port of `propagate_attachment_offsets`: folds a glyph's parent offset and the
/// advances between them into its own offset, recursively for the chain above.
///
/// `nesting_level` bounds the recursion; HarfBuzz passes `MAX_NESTING_LEVEL`.
void propagate_attachment_offsets(std::vector<GlyphPosition>& pos,
                                  const std::vector<std::pair<int64_t, int64_t>>& sums,
                                  size_t len, size_t i, Direction direction,
                                  size_t nesting_level);

/// Port of `position_finish_advances`: upstream it is empty (a hook kept for
/// symmetry with `position_finish_offsets`), and the port keeps it so the call
/// order in `shape()` matches.
void position_finish_advances(Buffer& buffer);

/// Port of `position_finish_offsets`: applies every recorded attachment.
void position_finish_offsets(Buffer& buffer);

} // namespace harfrust::ot
