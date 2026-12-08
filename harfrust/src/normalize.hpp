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

#include "buffer.hpp"
#include "ot/shaper/mod.hpp"
#include "shaper_font.hpp"
#include "unicode/mod.hpp"

namespace harfrust::normalize {

using ot::MAX_COMBINING_MARKS;
using ot::NormalizationMode;

/// Port of `NormalizeContext`: the shaper's hooks plus the font and buffer.
///
/// Rust threads this through every helper so the hooks can reach the plan. The
/// port has no plan yet, so the hooks take what they need directly and this
/// struct carries only the buffer and font.
struct NormalizeContext {
    Buffer* buffer = nullptr;
    const ShaperFont* font = nullptr;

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

/// Port of `decompose_unicode`.
[[nodiscard]] std::optional<std::pair<uint32_t, uint32_t>> decompose_unicode(uint32_t ab);

/// Port of `compose_unicode`.
[[nodiscard]] std::optional<uint32_t> compose_unicode(uint32_t a, uint32_t b);

/// Port of `normalize`.
///
/// `mode` is the shaper's `normalization_preference` already resolved (Rust
/// resolves `Auto` inside); `has_gpos_mark` is the plan field `Auto` reads;
/// `reorder_marks` is the shaper's hook, run over each mark run that was sorted.
[[nodiscard]] std::optional<bool> normalize(
    Buffer& buffer, const ShaperFont& font, NormalizationMode mode, bool has_gpos_mark,
    void (*reorder_marks)(Buffer&, size_t, size_t));

} // namespace harfrust::normalize
