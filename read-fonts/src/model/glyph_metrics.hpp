// Port of read-fonts-0.47.0/src/model/metrics/glyph.rs (the `sfnt` path at the
// font's default location).
//
// `harfrust`'s text shaper asks the font three things this file answers:
// horizontal advances (already read through `hmtx` elsewhere), vertical
// advances and glyph extents — the last two only matter for vertical text and
// for the fallback mark positioning a font without GPOS needs.
//
// Only the sources the port can draw from are read, which is the same set the
// `skrifa` outline port supports: `CBDT` bitmaps and `glyf` outlines. A font
// whose glyphs live in `sbix`, `COLR`, `VARC`, `CFF` or Type 1 charstrings
// therefore reports no extents here, and the port documents that instead of
// inventing a box. `usvg` never draws such a font in either engine, so nothing
// observable depends on the missing sources.
#pragma once

#include <cstdint>
#include <optional>
#include <utility>

// `font.hpp` is qualified because `svgtypes/src/font.hpp` has the same name and
// would otherwise win on the include path from this directory.
#include "../font.hpp"
#include "fixed.hpp"
#include "model/metrics.hpp"
#include "tables/cbdt.hpp"
#include "tables/glyf.hpp"
#include "tables/hmtx.hpp"
#include "types.hpp"

namespace read_fonts::model {

/// Port of `GlyphExtents<T>`: a bearing and a size rather than two corners.
///
/// `height` is "downward from `y_bearing`" and never negative; a caller whose
/// own extents count upward negates it.
template <typename T>
struct GlyphExtents {
    T x_bearing{};
    T y_bearing{};
    T width{};
    T height{};

    /// Port of `impl From<BoundingBox<T>> for GlyphExtents<T>`.
    ///
    /// The corners can be in either order; a reversed box still has a
    /// non-negative size.
    static GlyphExtents from_bounds(const types::BoundingBox<T>& bounds) {
        const T left = bounds.x_min < bounds.x_max ? bounds.x_min : bounds.x_max;
        const T right = bounds.x_min < bounds.x_max ? bounds.x_max : bounds.x_min;
        const T bottom = bounds.y_min < bounds.y_max ? bounds.y_min : bounds.y_max;
        const T top = bounds.y_min < bounds.y_max ? bounds.y_max : bounds.y_min;
        GlyphExtents out;
        out.x_bearing = left;
        out.y_bearing = top;
        out.width = right - left;
        out.height = top - bottom;
        return out;
    }
};

/// Port of `GlyphMetrics`, restricted to one glyph at a time.
///
/// Rust takes `&Font` and the font's global `Metrics`; the port carries a
/// `FontRef` by value so an instance can outlive the call that built it, and
/// re-reads the pair of tables it needs once at construction.
class GlyphMetrics {
public:
    /// Port of `GlyphMetrics::new` at the default location (no `HVAR`/`VVAR`
    /// deltas, no outline variation).
    static GlyphMetrics new_(const FontRef& font);

    /// Port of `GlyphMetrics::h_advance_exact`.
    [[nodiscard]] font_types::F48Dot16 h_advance_exact(types::GlyphId glyph) const;

    /// Port of `GlyphMetrics::v_advance_exact`.
    [[nodiscard]] font_types::F48Dot16 v_advance_exact(types::GlyphId glyph) const;

    /// Port of `GlyphMetrics::extents_exact`.
    [[nodiscard]] std::optional<GlyphExtents<font_types::F48Dot16>> extents_exact(
        types::GlyphId glyph) const;

    /// Port of `GlyphMetrics::v_origin_y_batched_with` in its two real cases:
    /// the `glyf` phantom point, and the extents fallback.
    ///
    /// A font with `VORG` (a CFF font) has no `glyf` outlines, so that source
    /// is not reachable here; `v_origin_y_exact` reports the fallback for it.
    [[nodiscard]] font_types::F48Dot16 v_origin_y_exact(types::GlyphId glyph) const;

    /// Port of `GlyphMetrics::states_vertical_advances`.
    [[nodiscard]] bool states_vertical_advances() const { return !v_metrics_.is_empty(); }

    /// Port of `GlyphMetrics::origin_line`: the line metrics, or one
    /// proportioned to the em.
    [[nodiscard]] LineExtents<font_types::F48Dot16> origin_line() const;

    /// Port of `GlyphMetrics::line_height`: the line without its gap.
    [[nodiscard]] font_types::F48Dot16 line_height() const;

    /// Port of the `extents` the vertical-origin fallback measures against ink.
    [[nodiscard]] uint16_t units_per_em() const { return units_per_em_; }

private:
    FontRef font_;
    Metrics global_;
    tables::hmtx::GlyphMetricRecords h_metrics_;
    tables::hmtx::GlyphMetricRecords v_metrics_;
    std::optional<std::pair<tables::glyf::Glyf, tables::glyf::Loca>> glyf_loca_;
    uint32_t num_glyphs_ = 0;
    uint16_t units_per_em_ = 1000;
};

} // namespace read_fonts::model
