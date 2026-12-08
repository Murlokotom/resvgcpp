// Port of harfrust-0.16.1/src/ot/layout.rs's `apply_layout_table`, and of the
// thin `gsub::substitute` / `gpos::position` wrappers around it.
//
// One function, `apply_layout_table`, drives a whole GSUB or GPOS pass: it walks
// the plan's stages in order, applies every lookup the stage lists, and runs the
// stage's pause hook afterwards. The lookup cache is built per application here,
// which is equivalent to upstream's per-font cache: the cache only ever repeats
// a pure function of the font bytes.

#pragma once

#include "ot/apply.hpp"
#include "ot/layout.hpp"
#include "ot/lookup/lookup.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"

namespace harfrust::ot {

/// Port of `apply_layout_table`.
void apply_layout_table(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer,
                        const LayoutTable* table);

/// Port of `gsub::substitute`.
void substitute(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer);

/// Port of `gpos::position`: the GPOS pass loops, without the attachment
/// bookkeeping that `shape()` wraps around them.
void position(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer);

/// Port of `substitute_start`: clears the buffer's digest and variables before a
/// GSUB pass.
void substitute_start(const ShaperFont& font, Buffer& buffer);

/// Port of `substitute_start_with_digest`.
void substitute_start_with_digest(const ShaperFont& font, Buffer& buffer);

} // namespace harfrust::ot
