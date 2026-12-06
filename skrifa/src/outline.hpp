// Port of the `OutlineContext` impl for `&Font` (read-fonts
// `src/model/font.rs:742-813`) and of `glyf::GlyfContext` (`src/model/glyph/
// outline/glyf.rs:200-360`), plus `OutlineGlyphs` from `src/model/glyph/
// outline/glyphs.rs`.
//
// `usvg` only ever draws with `DrawOptions::default()` (`ppem: None`), so the
// unscaled path documented in `glyf/outline/load.hpp` is the only one that
// matters. CFF/CFF2/Type1/VARC sources are not ported: the corpus has no such
// font, and `usvg`'s `cache.rs` treats a missing outline as "no glyph".
#pragma once

#include <array>
#include <optional>
#include <tuple>
#include <vector>

#include "font.hpp"
#include "tables/glyf.hpp"
#include "tables/glyf/outline/load.hpp"
#include "tables/glyf/outline/path.hpp"
#include "tables/hmtx.hpp"

namespace skrifa::outline {

/// Port of `OutlineSource`.
enum class OutlineSource { Glyf, Cff, Cff2, Type1, Varc };

/// Port of `DrawOptions`.
struct DrawOptions {
    /// Pixels per em to draw at, or `nullopt` for font units.
    std::optional<float> ppem;
    /// Where a `glyf` contour starts when its first point is off-curve.
    read_fonts::tables::glyf::outline::PathContourStart contour_start =
        read_fonts::tables::glyf::outline::PathContourStart::ScanBackward;
};

/// Port of `DrawnMetrics`.
struct DrawnMetrics {
    std::optional<float> h_advance;
    std::optional<float> x_bearing;
    bool has_overlaps = false;
};

/// Port of `PathSink` (read-fonts' trait, already declared in
/// `tables/glyf/outline/path.hpp`).
using PathSink = read_fonts::tables::glyf::outline::PathSink;

/// Port of the `OutlineContext` impl for `&Font`: the glyph, its metrics and
/// the horizontal line, read straight from the tables.
class FontOutlineContext : public read_fonts::tables::glyf::outline::OutlineContext {
public:
    explicit FontOutlineContext(const read_fonts::FontRef& font) : font_(&font) {}

    std::optional<read_fonts::tables::glyf::LocaGlyph> glyph(
        read_fonts::types::GlyphId gid) const override;
    std::tuple<int32_t, int32_t> h_metrics(read_fonts::types::GlyphId gid) const override;
    std::optional<std::tuple<int32_t, int32_t>> v_metrics(
        read_fonts::types::GlyphId gid) const override;
    std::tuple<int32_t, int32_t> h_line_metrics() const override;

private:
    const read_fonts::FontRef* font_;
};

/// Port of `GlyfContext::new`: returns `nullopt` when the font has no usable
/// `glyf`/`loca` pair.
class GlyfContext : public read_fonts::tables::glyf::outline::OutlineContext {
public:
    /// Port of `GlyfContext::new`.
    static std::optional<GlyfContext> new_(const read_fonts::FontRef& font);

    std::optional<read_fonts::tables::glyf::LocaGlyph> glyph(
        read_fonts::types::GlyphId gid) const override;
    std::tuple<int32_t, int32_t> h_metrics(read_fonts::types::GlyphId gid) const override;
    std::optional<std::tuple<int32_t, int32_t>> v_metrics(
        read_fonts::types::GlyphId gid) const override;
    std::tuple<int32_t, int32_t> h_line_metrics() const override;

private:
    /// Port of `GlyfContext::metrics`.
    std::tuple<int32_t, int32_t> metrics(
        const read_fonts::tables::hmtx::GlyphMetricRecords& records,
        read_fonts::types::GlyphId gid) const;

    const read_fonts::FontRef* font_ = nullptr;
    read_fonts::tables::glyf::Glyf glyf_;
    read_fonts::tables::glyf::Loca loca_;
    read_fonts::tables::hmtx::GlyphMetricRecords h_metrics_;
    read_fonts::tables::hmtx::GlyphMetricRecords v_metrics_;
    /// The ascender and descender that place vertical phantom points for a
    /// font with no vertical metrics.
    std::tuple<int32_t, int32_t> h_line_{0, 0};
    uint32_t num_glyphs_ = 0;
};

/// Port of `GlyfGlyph` restricted to what `cache.rs` uses.
class GlyfGlyph {
public:
    /// Port of `GlyfGlyph::new`.
    static std::optional<GlyfGlyph> new_(const GlyfContext& context,
                                        read_fonts::types::GlyphId gid);
    /// Port of `GlyfGlyph::glyph`.
    read_fonts::types::GlyphId glyph() const { return glyph_; }
    /// Port of `GlyfGlyph::draw`.
    std::optional<DrawnMetrics> draw(const DrawOptions& options, PathSink& sink) const;

private:
    const GlyfContext* context_ = nullptr;
    read_fonts::types::GlyphId glyph_;
};

/// Port of `OutlineGlyphs`: resolves the outline source once, then draws.
class OutlineGlyphs {
public:
    /// Port of `OutlineGlyphs::new` for `GlyphSourceOrder::DEFAULT`, limited to
    /// the `glyf` base source.
    static OutlineGlyphs new_(const read_fonts::FontRef& font);

    /// Port of `OutlineGlyphs::is_empty`.
    bool is_empty() const { return !glyf_; }
    /// Port of `OutlineGlyphs::len`.
    uint32_t len() const { return is_empty() ? 0 : glyph_count_; }
    /// Port of `OutlineGlyphs::source`.
    std::optional<OutlineSource> source() const {
        if (is_empty()) return std::nullopt;
        return OutlineSource::Glyf;
    }

    /// Port of `OutlineGlyphs::get`.
    std::optional<GlyfGlyph> get(read_fonts::types::GlyphId gid) const;

private:
    std::optional<GlyfContext> glyf_;
    uint32_t glyph_count_ = 0;
};

} // namespace skrifa::outline
