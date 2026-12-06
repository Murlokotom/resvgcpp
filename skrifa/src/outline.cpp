// Port of skrifa-0.50.0/src/outline/glyf/... and read-fonts'
// `OutlineContext for &Font`.
#include "outline.hpp"

#include "model/metrics.hpp"
#include "table_provider.hpp"

namespace skrifa::outline {

namespace {

using read_fonts::FontRef;
using read_fonts::tables::glyf::Glyph;
using read_fonts::tables::glyf::LocaGlyph;
using read_fonts::tables::hmtx::GlyphMetricRecords;
using read_fonts::types::GlyphId;

/// Port of `Font::num_glyphs`: `maxp.num_glyphs()`, or 0 without `maxp`.
uint32_t num_glyphs(const FontRef& font) {
    if (const auto maxp = read_fonts::provider::selected_maxp(font)) {
        return maxp->num_glyphs();
    }
    return 0;
}

/// Port of `selected_glyf_loca`: `GLYF`/`LOCA` win over `glyf`/`loca`, and the
/// `loca` element width comes from `head.indexToLocFormat`.
std::optional<std::pair<read_fonts::tables::glyf::Glyf, read_fonts::tables::glyf::Loca>>
selected_glyf_loca(const FontRef& font) {
    const auto head_table = read_fonts::provider::head(font);
    if (!head_table) return std::nullopt;
    const bool is_long = head_table->index_to_loc_format() == 1;
    // `GLYF`/`LOCA` are the extended variants; a present GLYF requires LOCA.
    const auto glyf_ext = font.table_data(read_fonts::types::Tag::new_tag("GLYF"));
    if (glyf_ext) {
        const auto loca_ext = font.table_data(read_fonts::types::Tag::new_tag("LOCA"));
        if (!loca_ext) return std::nullopt;
        return std::make_pair(read_fonts::tables::glyf::Glyf::read(*glyf_ext),
                              read_fonts::tables::glyf::Loca::read(*loca_ext, is_long));
    }
    const auto glyf_data = font.table_data(read_fonts::tables::glyf::Glyf::TAG);
    if (!glyf_data) return std::nullopt;
    const auto loca_data = font.table_data(read_fonts::tables::glyf::Loca::TAG);
    if (!loca_data) return std::nullopt;
    return std::make_pair(read_fonts::tables::glyf::Glyf::read(*glyf_data),
                          read_fonts::tables::glyf::Loca::read(*loca_data, is_long));
}

} // namespace

// ---------------------------------------------------------------- FontOutlineContext

std::optional<LocaGlyph> FontOutlineContext::glyph(GlyphId gid) const {
    const auto pair = selected_glyf_loca(*font_);
    if (!pair) return std::nullopt;
    return pair->second.get(gid, pair->first);
}

std::tuple<int32_t, int32_t> FontOutlineContext::h_metrics(GlyphId gid) const {
    const auto records = read_fonts::provider::h_glyph_metric_records(*font_);
    static const GlyphMetricRecords empty;
    const auto& metrics = records ? *records : empty;
    const auto bearing = metrics.stated_side_bearing(gid);
    return std::make_tuple(bearing ? bearing->to_i32() : 0,
                           metrics.stated_advance(num_glyphs(*font_), gid).to_i32());
}

std::optional<std::tuple<int32_t, int32_t>> FontOutlineContext::v_metrics(GlyphId gid) const {
    const auto records = read_fonts::provider::v_glyph_metric_records(*font_);
    if (!records || records->is_empty()) return std::nullopt;
    const auto bearing = records->stated_side_bearing(gid);
    return std::make_tuple(bearing ? bearing->to_i32() : 0,
                           records->stated_advance(num_glyphs(*font_), gid).to_i32());
}

std::tuple<int32_t, int32_t> FontOutlineContext::h_line_metrics() const {
    // Horizontal line metrics, mapped to `(0, 0)` when the font has none.
    const auto metrics = read_fonts::model::Metrics::from_sfnt(*font_);
    const auto line = metrics.h_line();
    if (!line) return std::make_tuple(0, 0);
    return std::make_tuple(line->ascender.to_i32(), line->descender.to_i32());
}

// ---------------------------------------------------------------- GlyfContext

std::optional<GlyfContext> GlyfContext::new_(const read_fonts::FontRef& font) {
    const auto pair = selected_glyf_loca(font);
    if (!pair) return std::nullopt;
    GlyfContext context;
    context.font_ = &font;
    context.glyf_ = pair->first;
    context.loca_ = pair->second;
    if (const auto h = read_fonts::provider::h_glyph_metric_records(font)) {
        context.h_metrics_ = *h;
    }
    if (const auto v = read_fonts::provider::v_glyph_metric_records(font)) {
        context.v_metrics_ = *v;
    }
    // `h_line` is only needed when the font has no vertical metrics.
    if (context.v_metrics_.is_empty()) {
        FontOutlineContext fallback(font);
        context.h_line_ = fallback.h_line_metrics();
    }
    context.num_glyphs_ = num_glyphs(font);
    return context;
}

std::optional<LocaGlyph> GlyfContext::glyph(GlyphId gid) const {
    return loca_.get(gid, glyf_);
}

std::tuple<int32_t, int32_t> GlyfContext::metrics(const GlyphMetricRecords& records,
                                                  GlyphId gid) const {
    const auto bearing = records.stated_side_bearing(gid);
    return std::make_tuple(bearing ? bearing->to_i32() : 0,
                           records.stated_advance(num_glyphs_, gid).to_i32());
}

std::tuple<int32_t, int32_t> GlyfContext::h_metrics(GlyphId gid) const {
    return metrics(h_metrics_, gid);
}

std::optional<std::tuple<int32_t, int32_t>> GlyfContext::v_metrics(GlyphId gid) const {
    if (v_metrics_.is_empty()) return std::nullopt;
    return metrics(v_metrics_, gid);
}

std::tuple<int32_t, int32_t> GlyfContext::h_line_metrics() const { return h_line_; }

// ---------------------------------------------------------------- GlyfGlyph

std::optional<GlyfGlyph> GlyfGlyph::new_(const GlyfContext& context, GlyphId gid) {
    // Port of `OutlinePlan::new`: a missing resource is an error, so the glyph
    // is not returned at all.
    const auto loca_glyph = context.glyph(gid);
    if (!loca_glyph) return std::nullopt;
    GlyfGlyph glyph;
    glyph.context_ = &context;
    glyph.glyph_ = gid;
    return glyph;
}

std::optional<DrawnMetrics> GlyfGlyph::draw(const DrawOptions& options, PathSink& sink) const {
    // `usvg` passes `DrawOptions::default()`, whose `ppem` is `None`. A size
    // would need the hinted/26.6 scaler, which this port does not implement, so
    // say so rather than draw the wrong outline.
    if (options.ppem) return std::nullopt;
    const auto outline = read_fonts::tables::glyf::outline::load_outline(*context_, glyph_);
    if (!outline) return std::nullopt;
    if (!outline->to_path(options.contour_start, sink)) return std::nullopt;
    DrawnMetrics metrics;
    // `DrawnMetrics` are `f32`: the 26.6 renderer value converted, not the raw
    // bits.
    metrics.h_advance = outline->adjusted_advance_width();
    metrics.x_bearing = outline->adjusted_lsb();
    metrics.has_overlaps = outline->has_overlaps;
    return metrics;
}

// ---------------------------------------------------------------- OutlineGlyphs

OutlineGlyphs OutlineGlyphs::new_(const read_fonts::FontRef& font) {
    OutlineGlyphs glyphs;
    glyphs.glyf_ = GlyfContext::new_(font);
    if (glyphs.glyf_) glyphs.glyph_count_ = num_glyphs(font);
    return glyphs;
}

std::optional<GlyfGlyph> OutlineGlyphs::get(GlyphId gid) const {
    // Port of `OutlineGlyphs::get`: a glyph past `len()` has no outline.
    if (gid.to_u32() >= len()) return std::nullopt;
    if (!glyf_) return std::nullopt;
    return GlyfGlyph::new_(*glyf_, gid);
}

} // namespace skrifa::outline
