// Port of harfrust-0.16.1/src/normalize.rs
//
// HarfBuzz's normalisation is not Unicode's: it decomposes, reorders marks by
// their *modified* combining class and recomposes, in three rounds over the
// buffer, and it short-circuits whenever a character already has a glyph in the
// font. That last part is why it is not just `unicode::decompose` in a loop: the
// whole point is to leave text alone when the font can already render it, and
// only take it apart when it cannot.

#pragma once

#include <optional>
#include <utility>

#include "buffer.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"
#include "unicode/mod.hpp"

namespace harfrust::normalize {

using ot::MAX_COMBINING_MARKS;
using ot::NormalizationMode;

/// Port of `NormalizeContext`: the plan, the buffer, the font and the two
/// normalisation hooks the shaper may override.
///
/// Rust stores the hooks in the context (`decompose`/`compose`, taken from
/// `plan.shaper` and defaulting to the Unicode ones). The port does the same,
/// so an Indic `decompose` really is what runs, rather than the Unicode one.
struct NormalizeContext {
    const ShapePlan* plan = nullptr;
    Buffer* buffer = nullptr;
    const ShaperFont* font = nullptr;
    ot::DecomposeFn decompose = nullptr;
    ot::ComposeFn compose = nullptr;

    /// Port of `nominal_glyph`.
    [[nodiscard]] std::optional<uint32_t> nominal_glyph(uint32_t codepoint) const {
        return font->nominal_glyph(codepoint);
    }
    /// Port of `variation_glyph`. Without a variation store this is the same as
    /// `nominal_glyph`, which is what upstream's `skrifa` path returns for a
    /// font with no `HVAR`/`GDEF` variations.
    [[nodiscard]] std::optional<uint32_t> variation_glyph(uint32_t codepoint,
                                                          uint32_t /*selector*/) const {
        return font->nominal_glyph(codepoint);
    }
};

/// Port of `decompose_unicode`: the default `decompose`.
[[nodiscard]] std::optional<std::pair<uint32_t, uint32_t>> decompose_unicode(
    const NormalizeContext& ctx, uint32_t ab);

/// Port of `compose_unicode`: the default `compose`.
[[nodiscard]] std::optional<uint32_t> compose_unicode(const NormalizeContext& ctx, uint32_t a,
                                                      uint32_t b);

/// Port of `normalize`.
///
/// Everything the hooks read comes from `plan`: the mode, `has_gpos_mark` (which
/// `Auto` reads) and the shaper's own `decompose`/`compose`/`reorder_marks`.
[[nodiscard]] std::optional<bool> normalize(const ShapePlan& plan, Buffer& buffer,
                                            const ShaperFont& font);

} // namespace harfrust::normalize
