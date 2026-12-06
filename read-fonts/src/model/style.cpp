// Port of read-fonts-0.47.0/src/model/metrics/style.rs (`from_sfnt`).

#include "model/style.hpp"

#include "model/metric.hpp"
#include "model/metrics.hpp"
#include "table_provider.hpp"

namespace read_fonts::model {

StyleMetrics StyleMetrics::from_sfnt(const FontRef& tables) {
    StyleMetrics metrics;
    const auto head_table = provider::head(tables);
    metrics.units_per_em = model::units_per_em(head_table ? head_table->units_per_em() : 0);

    if (auto os2_table = provider::os2(tables)) {
        metrics.subscript = ScriptMetrics<font_types::F48Dot16>{
            metric(os2_table->y_subscript_x_size()),
            metric(os2_table->y_subscript_y_size()),
            metric(os2_table->y_subscript_x_offset()),
            metric(os2_table->y_subscript_y_offset()),
        };
        metrics.superscript = ScriptMetrics<font_types::F48Dot16>{
            metric(os2_table->y_superscript_x_size()),
            metric(os2_table->y_superscript_y_size()),
            metric(os2_table->y_superscript_x_offset()),
            metric(os2_table->y_superscript_y_offset()),
        };
        metrics.strike_through = Decoration<font_types::F48Dot16>{
            metric(os2_table->y_strikeout_position()),
            metric(os2_table->y_strikeout_size()),
        };
    }
    if (auto post_table = provider::post(tables)) {
        metrics.underline = Decoration<font_types::F48Dot16>{
            metric(post_table->underline_position()),
            metric(post_table->underline_thickness()),
        };
        metrics.italic_angle = post_table->italic_angle();
        metrics.is_fixed_pitch = post_table->is_fixed_pitch() != 0;
    }

    return metrics;
}

} // namespace read_fonts::model
