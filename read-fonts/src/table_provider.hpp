// Port of read-fonts-0.47.0/src/table_provider.rs (the subset `usvg` reaches).
//
// `FontRef::table<D>()` already returns `nullopt` for both "missing" and
// "unparsable", but `prefer_extended` distinguishes them: a font that *has* an
// uppercase table which fails to parse is an error, not a reason to fall back
// to the lowercase one. The `selected_*` helpers below therefore test the
// `table_data` presence first, exactly like Rust's `TableIsMissing(tag)`
// match.
#pragma once

#include <optional>

#include "font.hpp"
#include "tables/cmap.hpp"
#include "tables/glyf.hpp"
#include "tables/head.hpp"
#include "tables/hhea.hpp"
#include "tables/hmtx.hpp"
#include "tables/maxp.hpp"
#include "tables/os2.hpp"
#include "tables/post.hpp"
#include "tables/vhea.hpp"
#include "tables/vmtx.hpp"
#include "types.hpp"

namespace read_fonts::provider {

/// Port of `TableProvider::head`.
inline std::optional<tables::head::Head> head(const FontRef& font) {
    return font.table<tables::head::Head>();
}

/// Port of `TableProvider::hhea` (the lowercase table only).
inline std::optional<tables::hhea::Hhea> hhea(const FontRef& font) {
    return font.table<tables::hhea::Hhea>();
}

/// Port of `TableProvider::hhea_extended`.
inline std::optional<tables::hhea::HheaExtended> hhea_extended(const FontRef& font) {
    return font.table<tables::hhea::HheaExtended>();
}

/// Port of `TableProvider::selected_hhea`.
inline std::optional<tables::hhea::SelectedHhea> selected_hhea(const FontRef& font) {
    if (font.table_data(tables::hhea::HheaExtended::TAG)) {
        auto ext = font.table<tables::hhea::HheaExtended>();
        if (!ext) return std::nullopt;
        return tables::hhea::SelectedHhea::extended(*ext);
    }
    auto orig = font.table<tables::hhea::Hhea>();
    if (!orig) return std::nullopt;
    return tables::hhea::SelectedHhea::original(*orig);
}

/// Port of `TableProvider::vhea`.
inline std::optional<tables::vhea::Vhea> vhea(const FontRef& font) {
    return font.table<tables::vhea::Vhea>();
}

/// Port of `TableProvider::vhea_extended`.
inline std::optional<tables::vhea::VheaExtended> vhea_extended(const FontRef& font) {
    return font.table<tables::vhea::VheaExtended>();
}

/// Port of `TableProvider::selected_vhea`.
inline std::optional<tables::vhea::SelectedVhea> selected_vhea(const FontRef& font) {
    if (font.table_data(tables::vhea::VheaExtended::TAG)) {
        auto ext = font.table<tables::vhea::VheaExtended>();
        if (!ext) return std::nullopt;
        return tables::vhea::SelectedVhea::extended(*ext);
    }
    auto orig = font.table<tables::vhea::Vhea>();
    if (!orig) return std::nullopt;
    return tables::vhea::SelectedVhea::original(*orig);
}

/// Port of `TableProvider::maxp`.
inline std::optional<tables::maxp::Maxp> maxp(const FontRef& font) {
    return font.table<tables::maxp::Maxp>();
}

/// Port of `TableProvider::maxp_extended`.
inline std::optional<tables::maxp::MaxpExtended> maxp_extended(const FontRef& font) {
    return font.table<tables::maxp::MaxpExtended>();
}

/// Port of `TableProvider::selected_maxp`.
inline std::optional<tables::maxp::SelectedMaxp> selected_maxp(const FontRef& font) {
    if (font.table_data(tables::maxp::MaxpExtended::TAG)) {
        auto ext = font.table<tables::maxp::MaxpExtended>();
        if (!ext) return std::nullopt;
        return tables::maxp::SelectedMaxp::extended(*ext);
    }
    auto orig = font.table<tables::maxp::Maxp>();
    if (!orig) return std::nullopt;
    return tables::maxp::SelectedMaxp::original(*orig);
}

/// Port of `TableProvider::os2`.
inline std::optional<tables::os2::Os2> os2(const FontRef& font) {
    return font.table<tables::os2::Os2>();
}

/// Port of `TableProvider::post`.
inline std::optional<tables::post::Post> post(const FontRef& font) {
    return font.table<tables::post::Post>();
}

/// Port of `TableProvider::cmap`.
inline std::optional<tables::cmap::Cmap> cmap(const FontRef& font) {
    return font.table<tables::cmap::Cmap>();
}

/// Port of `TableProvider::dmap` (ISO/IEC 14496-22:2026).
inline std::optional<tables::cmap::Dmap> dmap(const FontRef& font) {
    return font.table<tables::cmap::Dmap>();
}

/// Port of `CmapIterLimits::default_for_font`: `char::MAX` and the glyph count
/// from `selected_maxp` (or `u16::MAX` when the font has no `maxp`).
inline tables::cmap::CmapIterLimits cmap_iter_limits_for_font(const FontRef& font) {
    tables::cmap::CmapIterLimits limits;
    limits.max_char = 0x10FFFF;
    if (auto maxp_table = selected_maxp(font)) {
        limits.glyph_count = maxp_table->num_glyphs();
    } else {
        limits.glyph_count = 0xFFFF;
    }
    return limits;
}

/// Port of `TableProvider::hmtx` (the long-metric count comes from `hhea`).
inline std::optional<tables::hmtx::Hmtx> hmtx(const FontRef& font) {
    auto header = hhea(font);
    if (!header) return std::nullopt;
    auto data = font.table_data(tables::hmtx::Hmtx::TAG);
    if (!data) return std::nullopt;
    return tables::hmtx::Hmtx::read(*data, header->number_of_h_metrics());
}

/// Port of `TableProvider::hmtx_extended` (count from `HHEA`).
inline std::optional<tables::hmtx::HmtxExtended> hmtx_extended(const FontRef& font) {
    auto data = font.table_data(tables::hmtx::HmtxExtended::TAG);
    if (!data) return std::nullopt;
    auto count = hhea_extended(font);
    if (!count) return std::nullopt;
    return tables::hmtx::HmtxExtended::read(*data, count->number_of_h_metrics());
}

/// Port of `TableProvider::vmtx` (count from `vhea`).
inline std::optional<tables::vmtx::Vmtx> vmtx(const FontRef& font) {
    auto header = vhea(font);
    if (!header) return std::nullopt;
    auto data = font.table_data(tables::vmtx::Vmtx::TAG);
    if (!data) return std::nullopt;
    return tables::vmtx::Vmtx::read(*data, header->number_of_long_ver_metrics());
}

/// Port of `TableProvider::vmtx_extended` (count from `VHEA`).
inline std::optional<tables::vmtx::VmtxExtended> vmtx_extended(const FontRef& font) {
    auto data = font.table_data(tables::vmtx::VmtxExtended::TAG);
    if (!data) return std::nullopt;
    auto count = vhea_extended(font);
    if (!count) return std::nullopt;
    return tables::vmtx::VmtxExtended::read(*data, count->number_of_long_ver_metrics());
}

/// Port of `GlyphMetricRecords::read_horizontal`: `HMTX` before `hmtx`.
inline std::optional<tables::hmtx::GlyphMetricRecords> h_glyph_metric_records(
    const FontRef& font) {
    if (font.table_data(tables::hmtx::HmtxExtended::TAG)) {
        auto table = hmtx_extended(font);
        if (!table) return std::nullopt;
        return tables::hmtx::GlyphMetricRecords(table->h_metrics(), table->left_side_bearings());
    }
    auto table = hmtx(font);
    if (!table) return std::nullopt;
    return tables::hmtx::GlyphMetricRecords(table->h_metrics(), table->left_side_bearings());
}

/// Port of `GlyphMetricRecords::read_vertical`: `VMTX` before `vmtx`.
inline std::optional<tables::hmtx::GlyphMetricRecords> v_glyph_metric_records(
    const FontRef& font) {
    if (font.table_data(tables::vmtx::VmtxExtended::TAG)) {
        auto table = vmtx_extended(font);
        if (!table) return std::nullopt;
        return tables::hmtx::GlyphMetricRecords(table->v_metrics(), table->top_side_bearings());
    }
    auto table = vmtx(font);
    if (!table) return std::nullopt;
    return tables::hmtx::GlyphMetricRecords(table->v_metrics(), table->top_side_bearings());
}

/// Port of `TableProvider::glyf`.
inline std::optional<tables::glyf::Glyf> glyf(const FontRef& font) {
    return font.table<tables::glyf::Glyf>();
}

/// Port of `TableProvider::loca` with an explicit `is_long`.
inline std::optional<tables::glyf::Loca> loca(const FontRef& font, bool is_long) {
    auto data = font.table_data(tables::glyf::Loca::TAG);
    if (!data) return std::nullopt;
    return tables::glyf::Loca::read(*data, is_long);
}

} // namespace read_fonts::provider
