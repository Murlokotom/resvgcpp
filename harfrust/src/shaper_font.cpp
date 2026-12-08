// Port of harfrust-0.16.1/src/shaper_font.rs (the shaper-facing surface).

#include "shaper_font.hpp"

#include "table_provider.hpp"

namespace harfrust {

ShaperFont::ShaperFont(std::span<const uint8_t> data, uint32_t index) : data_(data) {
    const read_fonts::FontData font_data(data);
    const auto file = read_fonts::FontRef::from_index(font_data, index);
    if (!file.has_value()) return;

    // `cmap`: the shapers only ask "does this codepoint map", so the best
    // subtable is all that is needed.
    if (const auto cmap = read_fonts::provider::cmap(*file); cmap.has_value()) {
        if (const auto best = cmap->best_subtable(); best.has_value()) {
            cmap_ = std::get<2>(*best);
            has_cmap_ = true;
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
}

std::optional<uint32_t> ShaperFont::nominal_glyph(uint32_t codepoint) const {
    if (!has_cmap_) return std::nullopt;
    const auto glyph = cmap_.map_codepoint(codepoint);
    if (!glyph.has_value()) return std::nullopt;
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

} // namespace harfrust
