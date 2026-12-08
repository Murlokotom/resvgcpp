// Port of read-fonts-0.47.0/src/model/metrics/glyph.rs, restricted to the
// sources this port can draw from: `CBDT` bitmaps and `glyf` outlines.
//
// Two pieces of Rust live here besides `GlyphMetrics` itself:
//
//   * `impl OutlineContext for &Font` (model/font.rs), which the vertical
//     origin needs in order to read a glyph's phantom points. It is declared
//     here rather than reused from `skrifa` because read-fonts cannot depend on
//     skrifa; `skrifa::outline::FontOutlineContext` is the same Rust impl for
//     drawing, and both are ports of the same source.
//   * `glyf_v_origin_from_context`, the phantom-point reader.

#include "model/glyph_metrics.hpp"

#include <array>
#include <cmath>
#include <tuple>

#include "table_provider.hpp"
#include "tables/cbdt.hpp"
#include "tables/glyf/outline/load.hpp"
#include "tables/maxp.hpp"

namespace read_fonts::model {

namespace {

using font_types::F48Dot16;

/// Port of `selected_glyf_loca`: `GLYF`/`LOCA` win over `glyf`/`loca`, and the
/// `loca` element width comes from `head.indexToLocFormat`.
std::optional<std::pair<tables::glyf::Glyf, tables::glyf::Loca>> selected_glyf_loca(
    const FontRef& font) {
    const auto head_table = provider::head(font);
    if (!head_table) return std::nullopt;
    const bool is_long = head_table->index_to_loc_format() == 1;
    const auto glyf_ext = font.table_data(types::Tag::new_tag("GLYF"));
    if (glyf_ext) {
        const auto loca_ext = font.table_data(types::Tag::new_tag("LOCA"));
        if (!loca_ext) return std::nullopt;
        return std::make_pair(tables::glyf::Glyf::read(*glyf_ext),
                              tables::glyf::Loca::read(*loca_ext, is_long));
    }
    const auto glyf_data = font.table_data(tables::glyf::Glyf::TAG);
    if (!glyf_data) return std::nullopt;
    const auto loca_data = font.table_data(tables::glyf::Loca::TAG);
    if (!loca_data) return std::nullopt;
    return std::make_pair(tables::glyf::Glyf::read(*glyf_data),
                          tables::glyf::Loca::read(*loca_data, is_long));
}

/// Port of `extents_from_corners`.
GlyphExtents<F48Dot16> extents_from_corners(F48Dot16 x_min, F48Dot16 y_min, F48Dot16 x_max,
                                           F48Dot16 y_max) {
    const auto lower = [](F48Dot16 a, F48Dot16 b) { return a < b ? a : b; };
    const auto upper = [](F48Dot16 a, F48Dot16 b) { return a < b ? b : a; };
    GlyphExtents<F48Dot16> out;
    out.x_bearing = lower(x_min, x_max);
    out.y_bearing = upper(y_min, y_max);
    out.width = upper(x_min, x_max) - lower(x_min, x_max);
    out.height = upper(y_min, y_max) - lower(y_min, y_max);
    return out;
}

/// Port of `exact_extents`: widens `f32` extents to `F48Dot16`.
GlyphExtents<F48Dot16> exact_extents(const GlyphExtents<float>& extents) {
    const auto exact = [](float v) { return F48Dot16::from_f64(double(v)); };
    GlyphExtents<F48Dot16> out;
    out.x_bearing = exact(extents.x_bearing);
    out.y_bearing = exact(extents.y_bearing);
    out.width = exact(extents.width);
    out.height = exact(extents.height);
    return out;
}

/// Port of `BitmapGlyph::extents` for a glyph of a `CBDT` strike.
///
/// `from_bdt` validates the pixel view before a `BitmapGlyph` exists, so the
/// same checks run here: a strike whose metrics the port cannot interpret has
/// no extents rather than a guessed box.
std::optional<GlyphExtents<float>> cbdt_extents(uint16_t units_per_em,
                                                const BitmapSize& size, uint8_t bit_depth,
                                                const BitmapData& data) {
    if (size.ppem_x == 0 || size.ppem_y == 0) return std::nullopt;

    int32_t inner_x_bearing = 0;
    int32_t inner_y_bearing = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    if (!data.metrics.is_big) {
        const auto& m = data.metrics.small;
        inner_x_bearing = m.bearing_x;
        inner_y_bearing = m.bearing_y;
        width = m.width;
        height = m.height;
    } else {
        const auto& m = data.metrics.big;
        inner_x_bearing = m.hori_bearing_x;
        inner_y_bearing = m.hori_bearing_y;
        width = m.width;
        height = m.height;
    }

    if (data.content.kind != BitmapContent::Kind::Data) return std::nullopt;
    // Port of the `Pixels` construction in `BitmapGlyph::from_bdt`: a PNG
    // payload is taken as-is, a 32-bit byte-aligned one needs four bytes per
    // pixel, and a mask needs a depth of 1, 2, 4 or 8 with enough bytes.
    switch (data.content.format) {
        case BitmapDataFormat::Png:
            if (bit_depth != 32) return std::nullopt;
            break;
        case BitmapDataFormat::ByteAligned:
            if (bit_depth == 32) {
                const uint64_t need = uint64_t(width) * uint64_t(height) * 4;
                if (need > data.content.len) return std::nullopt;
            } else if (bit_depth == 1 || bit_depth == 2 || bit_depth == 4 || bit_depth == 8) {
                const uint64_t row = (uint64_t(width) * bit_depth + 7) / 8;
                if (row * uint64_t(height) > data.content.len) return std::nullopt;
            } else {
                return std::nullopt;
            }
            break;
        case BitmapDataFormat::BitAligned:
            if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8) {
                return std::nullopt;
            }
            if ((uint64_t(width) * uint64_t(height) * bit_depth + 7) / 8 > data.content.len) {
                return std::nullopt;
            }
            break;
    }

    // Port of `pixel_extents`: the bearing is to the top-left corner, and the
    // outer bearings are not included.
    const int32_t y_bearing = inner_y_bearing;  // `Origin::TopLeft` for `CBDT`
    const float upem = float(units_per_em);
    const auto scale = [upem](int32_t value, uint16_t ppem) {
        return float(std::round(float(value) * upem / float(ppem)));
    };

    GlyphExtents<float> out;
    out.x_bearing = scale(inner_x_bearing, size.ppem_x);
    out.y_bearing = scale(y_bearing, size.ppem_y);
    out.width = scale(int32_t(width), size.ppem_x);
    out.height = scale(int32_t(height), size.ppem_y);
    return out;
}

/// The context the vertical-origin phantom points are loaded through.
class MetricsOutlineContext : public tables::glyf::outline::OutlineContext {
public:
    MetricsOutlineContext(const FontRef& font, const tables::glyf::Glyf& glyf,
                          const tables::glyf::Loca& loca, const tables::hmtx::GlyphMetricRecords& h_metrics,
                          const tables::hmtx::GlyphMetricRecords& v_metrics, uint32_t num_glyphs,
                          std::tuple<int32_t, int32_t> h_line)
        : glyf_(glyf),
          loca_(loca),
          h_metrics_(h_metrics),
          v_metrics_(v_metrics),
          num_glyphs_(num_glyphs),
          h_line_(h_line) {
        (void)font;
    }

    std::optional<tables::glyf::LocaGlyph> glyph(types::GlyphId gid) const override {
        return loca_.get(gid, glyf_);
    }

    std::tuple<int32_t, int32_t> h_metrics(types::GlyphId gid) const override {
        const auto bearing = h_metrics_.stated_side_bearing(gid);
        return std::make_tuple(bearing ? bearing->to_i32() : 0,
                               h_metrics_.stated_advance(num_glyphs_, gid).to_i32());
    }

    std::optional<std::tuple<int32_t, int32_t>> v_metrics(types::GlyphId gid) const override {
        if (v_metrics_.is_empty()) return std::nullopt;
        const auto bearing = v_metrics_.stated_side_bearing(gid);
        return std::make_tuple(bearing ? bearing->to_i32() : 0,
                               v_metrics_.stated_advance(num_glyphs_, gid).to_i32());
    }

    std::tuple<int32_t, int32_t> h_line_metrics() const override { return h_line_; }

private:
    const tables::glyf::Glyf& glyf_;
    const tables::glyf::Loca& loca_;
    const tables::hmtx::GlyphMetricRecords& h_metrics_;
    const tables::hmtx::GlyphMetricRecords& v_metrics_;
    uint32_t num_glyphs_ = 0;
    std::tuple<int32_t, int32_t> h_line_{0, 0};
};

} // namespace

GlyphMetrics GlyphMetrics::new_(const FontRef& font) {
    GlyphMetrics out;
    out.font_ = font;
    out.global_ = Metrics::from_sfnt(font);
    out.num_glyphs_ = out.global_.num_glyphs;
    out.units_per_em_ = out.global_.units_per_em;
    if (const auto records = provider::h_glyph_metric_records(font)) {
        out.h_metrics_ = *records;
    }
    if (const auto records = provider::v_glyph_metric_records(font)) {
        out.v_metrics_ = *records;
    }
    out.glyf_loca_ = selected_glyf_loca(font);
    return out;
}

F48Dot16 GlyphMetrics::h_advance_exact(types::GlyphId glyph) const {
    return h_metrics_.stated_advance(num_glyphs_, glyph);
}

F48Dot16 GlyphMetrics::v_advance_exact(types::GlyphId glyph) const {
    if (v_metrics_.is_empty()) {
        // Such a font stacks its glyphs by the line it lays horizontal text on,
        // so every glyph advances the same.
        return line_height();
    }
    return v_metrics_.stated_advance(num_glyphs_, glyph);
}

std::optional<GlyphExtents<F48Dot16>> GlyphMetrics::extents_exact(types::GlyphId glyph) const {
    if (glyph.to_u32() >= num_glyphs_) return std::nullopt;

    // `GlyphSourceOrder::DEFAULT` tries `CBDT` before `glyf`; the corpus fonts
    // never state both, so this is the whole of the order the port reaches.
    const auto cblc_data = font_.table_data(types::Tag::new_tag("CBLC"));
    const auto cbdt_data_table = font_.table_data(types::Tag::new_tag("CBDT"));
    if (cblc_data && cbdt_data_table) {
        const auto cblc = Cblc::read(*cblc_data);
        if (!cblc) return std::nullopt;
        // `BitmapStrikes::select(None)` picks the largest strike; a glyph the
        // selected strike lacks has no extents, with no fallback to the next
        // source.
        const BitmapSize* best = nullptr;
        for (const auto& size : cblc->bitmap_sizes()) {
            if (best == nullptr || size.ppem_y > best->ppem_y) best = &size;
        }
        if (best == nullptr) return std::nullopt;
        const auto location = best->location(cblc->offset_data(), glyph.to_u32(), *cblc_data);
        if (!location) return std::nullopt;
        const auto data = cbdt_data(*cbdt_data_table, *location);
        if (!data) return std::nullopt;
        const auto extents = cbdt_extents(units_per_em_, *best, location->bit_depth, *data);
        if (!extents) return std::nullopt;
        return exact_extents(*extents);
    }

    if (!glyf_loca_) return std::nullopt;
    // Port of `stated_glyf_extents`: the box in the glyph header, with its
    // bearing from `hmtx`. The glyph is not loaded, because the header already
    // states the box at the default location.
    const auto& [glyf, loca] = *glyf_loca_;
    const auto outline = loca.get(glyph, glyf);
    if (!outline) return std::nullopt;
    if (outline->is_empty) return GlyphExtents<F48Dot16>{};
    if (outline->glyph.number_of_contours() == 0) return GlyphExtents<F48Dot16>{};
    auto extents = extents_from_corners(F48Dot16::from_i32(outline->glyph.x_min()),
                                        F48Dot16::from_i32(outline->glyph.y_min()),
                                        F48Dot16::from_i32(outline->glyph.x_max()),
                                        F48Dot16::from_i32(outline->glyph.y_max()));
    const auto bearing = h_metrics_.stated_side_bearing(glyph);
    extents.x_bearing = bearing ? *bearing : F48Dot16{};
    return extents;
}

F48Dot16 GlyphMetrics::v_origin_y_exact(types::GlyphId glyph) const {
    // Port of `v_origin_y_batched_with`: `VORG` (a CFF table) first, then the
    // loaded `glyf` phantom point, then the extents fallback.
    if (!v_metrics_.is_empty() && glyf_loca_) {
        const auto& [glyf, loca] = *glyf_loca_;
        const auto line = global_.h_line();
        const auto h_line = line ? std::make_tuple(line->ascender.to_i32(), line->descender.to_i32())
                                 : std::make_tuple(0, 0);
        const MetricsOutlineContext context(font_, glyf, loca, h_metrics_, v_metrics_,
                                            num_glyphs_, h_line);
        const auto outline = tables::glyf::outline::load_outline(context, glyph);
        if (outline) {
            // `phantom_points()[2].y as f64`, in font units: the port's
            // outline keeps 26.6 bits, so divide by 64 first.
            return F48Dot16::from_f64(double(outline->phantom[2].y) / 64.0);
        }
    }

    // The fallback measures against the ink: `origin_from_extents`.
    const auto extents = extents_exact(glyph);
    const auto line = origin_line();
    if (!extents) return line.ascender;
    const F48Dot16 line_height = line.ascender - line.descender;
    const F48Dot16 half = F48Dot16::from_bits((line_height - extents->height).bits >> 1);
    return extents->y_bearing + half;
}

LineExtents<F48Dot16> GlyphMetrics::origin_line() const {
    if (const auto line = global_.h_line()) return line->extents();
    // Port of the em-proportioned fallback: 0.8 em above the baseline.
    const double em = double(units_per_em_);
    const auto ascender = F48Dot16::from_f64(em * 0.8);
    return LineExtents<F48Dot16>{ascender, ascender - F48Dot16::from_i32(int32_t(units_per_em_))};
}

F48Dot16 GlyphMetrics::line_height() const {
    if (const auto line = global_.h_line()) return line->ascender - line->descender;
    return F48Dot16::from_i32(int32_t(units_per_em_));
}

} // namespace read_fonts::model
