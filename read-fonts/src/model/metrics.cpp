// Port of read-fonts-0.47.0/src/model/metrics/global.rs (`from_sfnt`, `h_line`).

#include "model/metrics.hpp"

#include "model/metric.hpp"
#include "table_provider.hpp"
#include "tables/os2.hpp"

namespace read_fonts::model {

Metrics Metrics::from_sfnt(const FontRef& tables) {
    // `usvg` passes an empty location, so there is no MVAR instance and every
    // `metric(...)` call below is the identity on `F48Dot16::from_i32`.
    Metrics metrics;

    const auto head_table = provider::head(tables);
    metrics.raw_units_per_em = head_table ? head_table->units_per_em() : 0;
    metrics.units_per_em = model::units_per_em(metrics.raw_units_per_em);
    if (head_table) {
        metrics.bounds = types::BoundingBox<font_types::F48Dot16>{
            font_types::F48Dot16::from_i32(head_table->x_min()),
            font_types::F48Dot16::from_i32(head_table->y_min()),
            font_types::F48Dot16::from_i32(head_table->x_max()),
            font_types::F48Dot16::from_i32(head_table->y_max()),
        };
    }
    if (auto maxp_table = provider::selected_maxp(tables)) {
        metrics.num_glyphs = maxp_table->num_glyphs();
    }
    if (auto hhea_table = provider::selected_hhea(tables)) {
        // `MVAR` names one horizontal ascender/descender/line gap between
        // `hhea` and the typographic set, so one delta would apply to both.
        metrics.hhea_line = make_line_box(metric(hhea_table->ascender()),
                                          metric(hhea_table->descender()),
                                          metric(hhea_table->line_gap()));
        metrics.max_h_advance = font_types::F48Dot16::from_i32(hhea_table->advance_width_max());
    }
    if (auto vhea_table = provider::selected_vhea(tables)) {
        metrics.vhea_line = make_line_box(metric(vhea_table->ascender()),
                                          metric(vhea_table->descender()),
                                          metric(vhea_table->line_gap()));
        metrics.max_v_advance = font_types::F48Dot16::from_i32(vhea_table->advance_height_max());
    }
    if (auto os2_table = provider::os2(tables)) {
        metrics.typo_line = make_line_box(metric(os2_table->s_typo_ascender()),
                                          metric(os2_table->s_typo_descender()),
                                          metric(os2_table->s_typo_line_gap()));
        metrics.win_line = LineExtents<font_types::F48Dot16>{
            metric(os2_table->us_win_ascent()),
            -metric(os2_table->us_win_descent()),
        };
        metrics.use_typo_metrics =
            os2_table->fs_selection().contains(tables::os2::SelectionFlags::USE_TYPO_METRICS);
        const auto x_height = os2_table->sx_height();
        if (x_height) metrics.x_height = metric(*x_height);
        const auto cap_height = os2_table->s_cap_height();
        if (cap_height) metrics.cap_height = metric(*cap_height);
        metrics.average_char_width = font_types::F48Dot16::from_i32(os2_table->x_avg_char_width());
    }

    return metrics;
}

std::optional<LineBoxF48> Metrics::h_line() const {
    // 1. The typographic line, if `OS/2` sets `USE_TYPO_METRICS`.
    if (typo_line && use_typo_metrics) return *typo_line;
    // 2. The `hhea` line, if either end is nonzero.
    if (hhea_line && has_nonzero_extent(*hhea_line)) return *hhea_line;
    // 3. The typographic line, if either end is nonzero.
    if (typo_line && has_nonzero_extent(*typo_line)) return *typo_line;
    // 4. The `OS/2` clipping line, with no gap. The clipping line has no gap
    // between one line and the next, so there is none to report.
    if (win_line) {
        return LineBoxF48{win_line->ascender, win_line->descender, font_types::F48Dot16{0}};
    }
    return hhea_line;
}

} // namespace read_fonts::model
