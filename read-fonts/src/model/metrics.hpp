// Port of read-fonts-0.47.0/src/model/metrics/global.rs (the `sfnt` path).
//
// `usvg` only ever asks for the metrics at the font's default location, so the
// `MVAR` delta plumbing reduces to "no deltas" and `metric()` is just
// `F48Dot16::from_i32`. Everything else -- the table selection, the `line_box`
// sign normalisation, the four-step `h_line` precedence and the unit clamp --
// is reproduced as written.
#pragma once

#include <cstdint>
#include <optional>

#include "fixed.hpp"
#include "types.hpp"

namespace read_fonts {
class FontRef;
} // namespace read_fonts

namespace read_fonts::model {

/// Port of `LineExtents<T>`.
template <typename T = font_types::F48Dot16>
struct LineExtents {
    T ascender{};
    T descender{};
};

/// Port of `LineBox<T>`.
template <typename T = font_types::F48Dot16>
struct LineBox {
    T ascender{};
    T descender{};
    T line_gap{};

    /// Port of `LineBox::extents`.
    LineExtents<T> extents() const { return LineExtents<T>{ascender, descender}; }
};

using LineBoxF48 = LineBox<font_types::F48Dot16>;

/// Port of `LineBox::has_nonzero_extent`.
inline bool has_nonzero_extent(const LineBoxF48& line) {
    return line.ascender != font_types::F48Dot16{0} || line.descender != font_types::F48Dot16{0};
}

/// Port of `units_per_em`: keep `stated` when it is between 16 and 16384,
/// otherwise use 1000 (matching HarfBuzz).
inline uint16_t units_per_em(uint16_t stated) {
    return (stated >= 16 && stated <= 16384) ? stated : uint16_t(1000);
}

/// Port of `line_box`: both ends are read by size alone, so a positive
/// descender still sits below the baseline.
inline LineBoxF48 make_line_box(font_types::F48Dot16 ascender, font_types::F48Dot16 descender,
                                font_types::F48Dot16 line_gap) {
    return LineBoxF48{ascender.abs(), -descender.abs(), line_gap};
}

/// Port of `Metrics`.
struct Metrics {
    /// Design units per em, clamped to `16..=16384`.
    uint16_t units_per_em = 0;
    /// Design units per em as written in `head` (0 when unreadable).
    uint16_t raw_units_per_em = 0;
    /// Number of glyphs in the font.
    uint32_t num_glyphs = 0;
    /// Box enclosing every glyph in the font.
    types::BoundingBox<font_types::F48Dot16> bounds{};
    /// Line metrics from `hhea`.
    std::optional<LineBoxF48> hhea_line;
    /// Widest advance of any glyph.
    std::optional<font_types::F48Dot16> max_h_advance;
    /// Line metrics from `vhea`.
    std::optional<LineBoxF48> vhea_line;
    /// Tallest advance of any glyph.
    std::optional<font_types::F48Dot16> max_v_advance;
    /// Typographic line metrics from `OS/2`.
    std::optional<LineBoxF48> typo_line;
    /// Whether `OS/2` asks for `typo_line` over `hhea_line`.
    bool use_typo_metrics = false;
    /// The `OS/2` clipping line, descender negated.
    std::optional<LineExtents<font_types::F48Dot16>> win_line;
    /// Height of a lowercase x.
    std::optional<font_types::F48Dot16> x_height;
    /// Height of a capital letter.
    std::optional<font_types::F48Dot16> cap_height;
    /// Average glyph width, as the font reports it.
    std::optional<font_types::F48Dot16> average_char_width;

    /// Port of `Metrics::from_sfnt` at an empty location (no `MVAR`).
    static Metrics from_sfnt(const FontRef& tables);

    /// Port of `Metrics::h_line`.
    std::optional<LineBoxF48> h_line() const;
};

} // namespace read_fonts::model
