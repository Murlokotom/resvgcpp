// Port of harfrust-0.16.1/src/shaper_font.rs (the shaper-facing surface).

#include "shaper_font.hpp"

#include "ot/shaper/arabic_pua_table.hpp"
#include "tables/os2.hpp"

#include "saturating.hpp"
#include "table_provider.hpp"

namespace harfrust {

ShaperFont::ShaperFont(std::span<const uint8_t> data, uint32_t index) : data_(data) {
    const read_fonts::FontData font_data(data);
    const auto file = read_fonts::FontRef::from_index(font_data, index);
    if (!file.has_value()) return;
    valid_ = true;

    // `cmap`: the shapers only ask "does this codepoint map", so the best
    // subtable is all that is needed.
    if (const auto cmap = read_fonts::provider::cmap(*file); cmap.has_value()) {
        if (const auto best = cmap->best_subtable(); best.has_value()) {
            cmap_ = std::get<2>(*best);
            has_cmap_ = true;
            // Kept for `symbol_font_page`, which upstream reads lazily.
            for (const auto& record : cmap->encoding_records()) {
                if (record.is_symbol()) {
                    symbol_charmap_ = true;
                    break;
                }
            }
        }
    }

    if (const auto head = read_fonts::provider::head(*file); head.has_value()) {
        units_per_em_ = head->units_per_em();
    }

    // `hmtx` records, through the same provider the `skrifa` port uses.
    if (const auto metrics = read_fonts::provider::h_glyph_metric_records(*file);
        metrics.has_value()) {
        h_metrics_ = *metrics;
    }

    // Port of `ShaperFont::glyph_metrics`: built on first use upstream, but it
    // reads the same tables the constructor already touches, so the port builds
    // it eagerly and the accessors stay `const`.
    glyph_metrics_.emplace(read_fonts::model::GlyphMetrics::new_(*file));

    // Port of `ShaperFont::ot`: the GSUB/GPOS/GDEF view. A missing table is an
    // empty slice, which `OtData::new_` treats as absent.
    static const read_fonts::FontData no_table{};
    const auto table_data = [&](read_fonts::types::Tag tag) {
        const auto bytes = file->table_data(tag);
        return bytes ? *bytes : no_table;
    };
    ot_.emplace(ot::OtData::new_(table_data(read_fonts::types::Tag::new_tag("GSUB")),
                                 table_data(read_fonts::types::Tag::new_tag("GPOS")),
                                 table_data(read_fonts::types::Tag::new_tag("GDEF"))));

    // Port of `symbol_font_page`'s OS/2 read: kept for `nominal_glyph`.
    os2_ = read_fonts::tables::os2::Os2::read(table_data(read_fonts::types::Tag::new_tag("OS/2")));

    // Port of `ShaperFont::new`'s AAT setup: build the tables once, so a font
    // without any costs nothing beyond the presence checks.
    {

        const auto gsub_len = uint32_t(table_data(read_fonts::types::Tag::new_tag("GSUB")).len());
        const auto gdef_len = uint32_t(table_data(read_fonts::types::Tag::new_tag("GDEF")).len());
        uint32_t num_glyphs = 0;
        if (const auto maxp = read_fonts::provider::maxp(*file); maxp.has_value()) {
            num_glyphs = uint32_t(maxp->num_glyphs());
        }
        const bool any_aat = !table_data(read_fonts::types::Tag::new_tag("morx")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("mort")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("kern")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("kerx")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("trak")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("ankr")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("feat")).is_empty() ||
                             !table_data(read_fonts::types::Tag::new_tag("ltag")).is_empty();
        // Port of `LayoutCache::new`: `trak` applies only when the font also has
        // a `STAT` table, which is how HarfBuzz detects a "modern" font.
        apply_trak_ = !table_data(read_fonts::types::Tag::new_tag("trak")).is_empty() &&
                      !table_data(read_fonts::types::Tag::new_tag("STAT")).is_empty();

        if (any_aat) {
            aat_cache_.emplace(table_data(read_fonts::types::Tag::new_tag("morx")), table_data(read_fonts::types::Tag::new_tag("mort")),
                               table_data(read_fonts::types::Tag::new_tag("kern")), table_data(read_fonts::types::Tag::new_tag("kerx")),
                               table_data(read_fonts::types::Tag::new_tag("trak")), table_data(read_fonts::types::Tag::new_tag("ankr")),
                               table_data(read_fonts::types::Tag::new_tag("feat")), table_data(read_fonts::types::Tag::new_tag("ltag")),
                               num_glyphs, gsub_len, gdef_len);
            aat_data_.reset(&aat_cache_->tables());
            // The lazy per-table caches (`kern`, `kerx`, `morx`) live on the
            // `AatCache`, and `AatData` reaches them through this pointer.
            aat_data_.set_cache(&*aat_cache_);
        }
    }
}

uint16_t ShaperFont::symbol_font_page() const {
    // Port of `ShaperFont::symbol_font_page`: only a symbol charmap has one, and
    // only a version-0 OS/2 carries the legacy page in `fs_selection`.
    if (!symbol_charmap_) return 0;
    if (!os2_.has_value() || os2_->version() != 0) return 0;
    // `fs_selection_byte_range().start & 0xFF00`: the high byte, which the
    // version-0 table stores there rather than in `ul_code_page_range`.
    return uint16_t(os2_->fs_selection().bits & 0xFF00);
}

std::optional<uint32_t> ShaperFont::nominal_glyph(uint32_t codepoint) const {
    if (!has_cmap_) return std::nullopt;
    auto glyph = cmap_.map_codepoint(codepoint);
    if (!glyph.has_value()) {
        // Port of `map_unicode`'s `or_else`: legacy symbol fonts encode Arabic
        // through a PUA table selected by the OS/2 page.
        const uint16_t page = symbol_font_page();
        uint32_t mapped = 0;
        if (page == 0xB200) {
            mapped = ot::arabic_pua::arabic_pua_simp_map(codepoint);
        } else if (page == 0xB300) {
            mapped = ot::arabic_pua::arabic_pua_trad_map(codepoint);
        }
        if (mapped == 0) return std::nullopt;
        glyph = cmap_.map_codepoint(mapped);
        if (!glyph.has_value()) return std::nullopt;
    }
    // Port of `skrifa`'s `nominal_glyph`: glyph 0 means "not mapped" unless the
    // codepoint is U+0000 itself. A subtable can map a codepoint *to* glyph 0,
    // which the shapers must treat as absent.
    if (glyph->to_u32() == 0 && codepoint != 0) return std::nullopt;
    return glyph->to_u32();
}

int32_t ShaperFont::glyph_h_advance(uint32_t glyph) const {
    const auto advance =
        h_metrics_.advance(read_fonts::types::GlyphId{static_cast<uint16_t>(glyph)});
    return advance.has_value() ? int32_t(*advance) : 0;
}

int32_t ShaperFont::glyph_v_advance(uint32_t glyph) const {
    if (!glyph_metrics_.has_value()) return 0;
    // Port of `default_glyph_v_advance`: a font with no vertical metrics stacks
    // glyphs by its horizontal line instead, and `v_advance_exact` already does
    // that. The result is negated because a vertical advance runs downward.
    const auto advance = glyph_metrics_->v_advance_exact(read_fonts::types::GlyphId{glyph});
    return saturating_neg_i32(scale_.clamp_y_advance(advance.to_i32()));
}

int32_t ShaperFont::glyph_v_origin_y(uint32_t glyph) const {
    if (!glyph_metrics_.has_value()) return 0;
    return glyph_metrics_->v_origin_y_exact(read_fonts::types::GlyphId{glyph}).to_i32();
}

std::optional<GlyphExtents> ShaperFont::glyph_extents(uint32_t glyph) const {
    if (!glyph_metrics_.has_value()) return std::nullopt;
    const auto exact = glyph_metrics_->extents_exact(read_fonts::types::GlyphId{glyph});
    if (!exact.has_value()) return std::nullopt;
    // Port of `default_glyph_extents`: the font's box is measured downward from
    // `y_bearing`, while `GlyphExtents` here counts upward, so the height is
    // negated before scaling.
    GlyphExtents raw;
    raw.x_bearing = exact->x_bearing.to_i32();
    raw.y_bearing = exact->y_bearing.to_i32();
    raw.width = exact->width.to_i32();
    raw.height = saturating_neg_i32(exact->height.to_i32());
    return scale_.scale_extents(raw);
}

} // namespace harfrust
