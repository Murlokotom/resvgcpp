#include "shaders/sweep_gradient.hpp"

#include <cmath>
#include <utility>

#include "pipeline/mod.hpp"
#include "pipeline/stage.hpp"

namespace tiny_skia {

using tiny_skia_path::scalar::is_nearly_equal_within_tolerance;

// Port of sweep_gradient.rs SweepGradient::new.
std::optional<Shader> SweepGradient::new_(Point center, float start_angle, float end_angle,
                                         std::vector<GradientStop> stops, SpreadMode mode,
                                         Transform transform) {
    if (!std::isfinite(start_angle) || !std::isfinite(end_angle) || start_angle > end_angle) {
        return std::nullopt;
    }

    if (stops.empty()) return std::nullopt;
    if (stops.size() == 1) return Shader::SolidColor(stops[0].color);

    if (!transform.invert()) return std::nullopt;

    if (is_nearly_equal_within_tolerance(start_angle, end_angle, DEGENERATE_THRESHOLD)) {
        if (mode == SpreadMode::Pad && end_angle > DEGENERATE_THRESHOLD) {
            // In this case, the first color is repeated from 0 to the angle, then a hardstop
            // switches to the last color (all other colors are compressed to the infinitely
            // thin interpolation region).
            Color front_color = stops.front().color;
            Color back_color = stops.back().color;
            std::vector<GradientStop> new_stops;
            new_stops.clear();
            new_stops.push_back(GradientStop::new_(0.0f, front_color));
            new_stops.push_back(GradientStop::new_(1.0f, front_color));
            new_stops.push_back(GradientStop::new_(1.0f, back_color));
            return new_(center, 0.0f, end_angle, std::move(new_stops), mode, transform);
        }
        // TODO: Consider making a degenerate fallback shader similar to Skia. Tiny Skia
        // currently opts to return `None` in some places.
        return std::nullopt;
    }

    if (start_angle <= 0.0f && end_angle >= 360.0f) {
        mode = SpreadMode::Pad;
    }

    float t0 = start_angle / 360.0f;
    float t1 = end_angle / 360.0f;

    auto g = std::make_shared<SweepGradient>();
    g->base = Gradient::new_(std::move(stops), mode, transform,
                             Transform::from_translate(-center.x, -center.y));
    g->t0 = t0;
    g->t1 = t1;
    return Shader::SweepGradientShader(g);
}

// Port of sweep_gradient.rs SweepGradient::push_stages.
bool SweepGradient::push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const {
    float scale = 1.0f / (t1 - t0);
    float bias = -scale * t0;
    p.ctx.two_point_conical_gradient.p0 = scale;
    p.ctx.two_point_conical_gradient.p1 = bias;
    return base.push_stages(
        p, cs,
        [&](pipeline::RasterPipelineBuilder& pb) {
            pb.push(pipeline::Stage::XYToUnitAngle);
            if (scale != 1.0f && bias != 0.0f) {
                pb.push(pipeline::Stage::ApplyConcentricScaleBias);
            }
        },
        [](pipeline::RasterPipelineBuilder&) {});
}

} // namespace tiny_skia
