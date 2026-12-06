#include "shaders/gradient.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

#include "pipeline/mod.hpp"
#include "pipeline/stage.hpp"

namespace tiny_skia {

using tiny_skia_path::scalar::is_nearly_equal;

using pipeline::GradientColor;
using pipeline::GradientCtx;

namespace {

GradientColor gradient_color_from_color(Color c) {
    return GradientColor::new_(c.red(), c.green(), c.blue(), c.alpha());
}

} // namespace

// Port of gradient.rs GradientStop::new.
GradientStop GradientStop::new_(float position, Color color) {
    return {tiny_skia_path::NormalizedF32::new_clamped(position), color};
}

// Port of gradient.rs Gradient::new.
Gradient Gradient::new_(std::vector<GradientStop> stops, SpreadMode tile_mode,
                        Transform transform, Transform points_to_unit) {
    assert(stops.size() > 1);

    // Note: we let the caller skip the first and/or last position.
    // i.e. pos[0] = 0.3, pos[1] = 0.7
    // In these cases, we insert dummy entries to ensure that the final data
    // will be bracketed by [0, 1].
    bool dummy_first = stops[0].position.get() != 0.0f;
    bool dummy_last = stops.back().position.get() != 1.0f;

    if (dummy_first) stops.insert(stops.begin(), GradientStop::new_(0.0f, stops[0].color));
    if (dummy_last) stops.push_back(GradientStop::new_(1.0f, stops.back().color));

    bool colors_are_opaque = true;
    for (auto& p : stops) {
        if (!p.color.is_opaque()) { colors_are_opaque = false; break; }
    }

    // Pin the last value to 1.0, and make sure positions are monotonic.
    size_t start_index = dummy_first ? 0 : 1;
    float prev = 0.0f;
    bool has_uniform_stops = true;
    float uniform_step = stops[start_index].position.get() - prev;
    for (size_t i = start_index; i < stops.size(); ++i) {
        float curr;
        if (i + 1 == stops.size()) {
            // The last one must be zero.
            curr = 1.0f;
        } else {
            float v = stops[i].position.get();
            curr = std::clamp(v, prev, 1.0f);
        }
        has_uniform_stops = has_uniform_stops && is_nearly_equal(uniform_step, curr - prev);
        stops[i].position = tiny_skia_path::NormalizedF32::new_clamped(curr);
        prev = curr;
    }

    Gradient g;
    g.stops = std::move(stops);
    g.tile_mode = tile_mode;
    g.transform = transform;
    g.points_to_unit = points_to_unit;
    g.colors_are_opaque = colors_are_opaque;
    g.has_uniform_stops = has_uniform_stops;
    return g;
}

// Port of gradient.rs Gradient::push_stages.
bool Gradient::push_stages(pipeline::RasterPipelineBuilder& p, ColorSpace cs,
                           const std::function<void(pipeline::RasterPipelineBuilder&)>& push_stages_pre,
                           const std::function<void(pipeline::RasterPipelineBuilder&)>& push_stages_post) const {
    p.push(pipeline::Stage::SeedShader);

    auto ts_inv = transform.invert();
    if (!ts_inv) {
        // log::warn!("failed to invert a gradient transform. Nothing will be rendered");
        return false;
    }
    auto ts = ts_inv->post_concat(points_to_unit);
    p.push_transform(ts);

    if (push_stages_pre) push_stages_pre(p);

    switch (tile_mode) {
        case SpreadMode::Reflect: p.push(pipeline::Stage::ReflectX1); break;
        case SpreadMode::Repeat: p.push(pipeline::Stage::RepeatX1); break;
        case SpreadMode::Pad:
            if (has_uniform_stops) {
                // We clamp only when the stops are evenly spaced.
                // If not, there may be hard stops, and clamping ruins hard stops at 0 and/or 1.
                // In that case, we must make sure we're using the general "gradient" stage,
                // which is the only stage that will correctly handle unclamped t.
                p.push(pipeline::Stage::PadX1);
            }
            break;
    }

    // The two-stop case with stops at 0 and 1.
    if (stops.size() == 2) {
        assert(has_uniform_stops);

        auto c0 = ColorSpace_expand_color(cs, stops[0].color);
        auto c1 = ColorSpace_expand_color(cs, stops[1].color);

        p.ctx.evenly_spaced_2_stop_gradient = pipeline::EvenlySpaced2StopGradientCtx{};
        p.ctx.evenly_spaced_2_stop_gradient.factor = GradientColor::new_(
            c1.red() - c0.red(),
            c1.green() - c0.green(),
            c1.blue() - c0.blue(),
            c1.alpha() - c0.alpha());
        p.ctx.evenly_spaced_2_stop_gradient.bias = gradient_color_from_color(c0);

        p.push(pipeline::Stage::EvenlySpaced2StopGradient);
    } else {
        // Unlike Skia, we do not support the `evenly_spaced_gradient` stage.
        // In our case, there is no performance difference.

        pipeline::GradientCtx ctx;

        // Note: In order to handle clamps in search, the search assumes
        // a stop conceptually placed at -inf.
        // Therefore, the max number of stops is `stops.len() + 1`.
        //
        // We also need at least 16 values for lowp pipeline.
        ctx.factors.reserve(std::max(stops.size() + 1, static_cast<size_t>(16)));
        ctx.biases.reserve(std::max(stops.size() + 1, static_cast<size_t>(16)));

        ctx.t_values.reserve(stops.size() + 1);

        // Remove the dummy stops inserted by Gradient::new
        // because they are naturally handled by the search method.
        size_t first_stop = 0, last_stop = 1;
        if (stops.size() > 2) {
            first_stop = (stops[0].color != stops[1].color) ? 0 : 1;

            size_t len = stops.size();
            last_stop = (stops[len - 2].color != stops[len - 1].color) ? (len - 1) : (len - 2);
        }

        float t_l = stops[first_stop].position.get();
        auto c_l = gradient_color_from_color(ColorSpace_expand_color(cs, stops[first_stop].color));
        ctx.push_const_color(c_l);
        ctx.t_values.push_back(tiny_skia_path::NormalizedF32::ZERO);
        // N.B. lastStop is the index of the last stop, not one after.
        for (size_t i = first_stop; i < last_stop; ++i) {
            float t_r = stops[i + 1].position.get();
            auto c_r = gradient_color_from_color(ColorSpace_expand_color(cs, stops[i + 1].color));
            assert(t_l <= t_r);
            if (t_l < t_r) {
                // For each stop we calculate a bias B and a scale factor F, such that
                // for any t between stops n and n+1, the color we want is B[n] + F[n]*t.
                auto f = GradientColor::new_(
                    (c_r.r - c_l.r) / (t_r - t_l),
                    (c_r.g - c_l.g) / (t_r - t_l),
                    (c_r.b - c_l.b) / (t_r - t_l),
                    (c_r.a - c_l.a) / (t_r - t_l));
                ctx.factors.push_back(f);

                ctx.biases.push_back(GradientColor::new_(
                    c_l.r - f.r * t_l,
                    c_l.g - f.g * t_l,
                    c_l.b - f.b * t_l,
                    c_l.a - f.a * t_l));

                ctx.t_values.push_back(tiny_skia_path::NormalizedF32::new_clamped(t_l));
            }

            t_l = t_r;
            c_l = c_r;
        }

        ctx.push_const_color(c_l);
        ctx.t_values.push_back(tiny_skia_path::NormalizedF32::new_clamped(t_l));

        ctx.len = ctx.factors.size();

        // All lists must have the same length.
        assert(ctx.factors.size() == ctx.t_values.size());
        assert(ctx.biases.size() == ctx.t_values.size());

        // Will with zeros until we have enough data to fit into F32x16.
        while (ctx.factors.size() < 16) {
            ctx.factors.push_back(GradientColor::new_(0.0f, 0.0f, 0.0f, 0.0f));
            ctx.biases.push_back(GradientColor::new_(0.0f, 0.0f, 0.0f, 0.0f));
        }

        p.push(pipeline::Stage::Gradient);
        p.ctx.gradient = std::move(ctx);
    }

    if (!colors_are_opaque) p.push(pipeline::Stage::Premultiply);

    if (push_stages_post) push_stages_post(p);

    return true;
}

// Port of gradient.rs Gradient::apply_opacity.
void Gradient::apply_opacity(float opacity) {
    for (auto& stop : stops) stop.color.apply_opacity(opacity);

    bool opaque = true;
    for (auto& p : stops) {
        if (!p.color.is_opaque()) { opaque = false; break; }
    }
    colors_are_opaque = opaque;
}

} // namespace tiny_skia
