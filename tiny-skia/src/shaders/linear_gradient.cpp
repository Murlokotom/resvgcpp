#include "shaders/linear_gradient.hpp"

#include <cassert>
#include <cmath>
#include <utility>

#include "pipeline/mod.hpp"
#include "wide/f32x4_t.hpp"

namespace tiny_skia {

using tiny_skia_path::scalar::is_nearly_zero_within_tolerance;

namespace {

// Port of linear_gradient.rs ts_from_sin_cos_at.
Transform ts_from_sin_cos_at(float sinv, float cosv, float px, float py) {
    auto sdot = [](float a, float b, float c, float d) { return a * b + c * d; };
    float cos_inv = 1.0f - cosv;
    return Transform::from_row(cosv, sinv, -sinv, cosv,
                               sdot(sinv, py, cos_inv, px),
                               sdot(-sinv, px, cos_inv, py));
}

// Port of linear_gradient.rs points_to_unit_ts.
std::optional<Transform> points_to_unit_ts(Point start, Point end) {
    Point vec = end - start;
    float mag = vec.length();
    float inv = mag != 0.0f ? 1.0f / mag : 0.0f;

    vec.x *= inv;
    vec.y *= inv;

    Transform ts = ts_from_sin_cos_at(-vec.y, vec.x, start.x, start.y);
    ts = ts.post_translate(-start.x, -start.y);
    ts = ts.post_scale(inv, inv);
    return ts;
}

// Port of linear_gradient.rs average_gradient_color.
Color average_gradient_color(const std::vector<GradientStop>& points) {
    using wide::f32x4;

    auto load_color = [](Color c) {
        return f32x4(std::array<float, 4>{c.red(), c.green(), c.blue(), c.alpha()});
    };
    auto store_color = [](f32x4 c) {
        auto a = c.v;
        return *Color::from_rgba(a[0], a[1], a[2], a[3]);
    };

    assert(!points.empty());

    // The gradient is a piecewise linear interpolation between colors. For a given interval,
    // the integral between the two endpoints is 0.5 * (ci + cj) * (pj - pi), which provides that
    // intervals average color. The overall average color is thus the sum of each piece. The thing
    // to keep in mind is that the provided gradient definition may implicitly use p=0 and p=1.
    f32x4 blend = f32x4::splat(0.0f);

    // Bake 1/(colorCount - 1) uniform stop difference into this scale factor
    f32x4 w_scale = f32x4::splat(0.5f);

    for (size_t i = 0; i + 1 < points.size(); ++i) {
        // Calculate the average color for the interval between pos(i) and pos(i+1)
        f32x4 c0 = load_color(points[i].color);
        f32x4 c1 = load_color(points[i + 1].color);
        // when pos == null, there are colorCount uniformly distributed stops, going from 0 to 1,
        // so pos[i + 1] - pos[i] = 1/(colorCount-1)
        float w = points[i + 1].position.get() - points[i].position.get();
        blend = blend + w_scale * f32x4::splat(w) * (c1 + c0);
    }

    // Now account for any implicit intervals at the start or end of the stop definitions
    if (points[0].position.get() > 0.0f) {
        // The first color is fixed between p = 0 to pos[0], so 0.5 * (ci + cj) * (pj - pi)
        // becomes 0.5 * (c + c) * (pj - 0) = c * pj
        f32x4 c = load_color(points[0].color);
        blend = blend + f32x4::splat(points[0].position.get()) * c;
    }

    size_t last_idx = points.size() - 1;
    if (points[last_idx].position.get() < 1.0f) {
        // The last color is fixed between pos[n-1] to p = 1, so 0.5 * (ci + cj) * (pj - pi)
        // becomes 0.5 * (c + c) * (1 - pi) = c * (1 - pi)
        f32x4 c = load_color(points[last_idx].color);
        blend = blend + (f32x4::splat(1.0f) - f32x4::splat(points[last_idx].position.get())) * c;
    }

    return store_color(blend);
}

} // namespace

// Port of linear_gradient.rs LinearGradient::new.
std::optional<Shader> LinearGradient::new_(Point start, Point end, std::vector<GradientStop> stops,
                                          SpreadMode mode, Transform transform) {
    if (stops.empty()) return std::nullopt;

    if (stops.size() == 1) return Shader::SolidColor(stops[0].color);

    float length = (end - start).length();
    if (!std::isfinite(length)) return std::nullopt;

    if (is_nearly_zero_within_tolerance(length, DEGENERATE_THRESHOLD)) {
        // Degenerate gradient, the only tricky complication is when in clamp mode,
        // the limit of the gradient approaches two half planes of solid color
        // (first and last). However, they are divided by the line perpendicular
        // to the start and end point, which becomes undefined once start and end
        // are exactly the same, so just use the end color for a stable solution.
        //
        // Except for special circumstances of clamped gradients,
        // every gradient shape (when degenerate) can be mapped to the same fallbacks.
        // The specific shape factories must account for special clamped conditions separately,
        // this will always return the last color for clamped gradients.
        switch (mode) {
            case SpreadMode::Pad:
                // Depending on how the gradient shape degenerates,
                // there may be a more specialized fallback representation
                // for the factories to use, but this is a reasonable default.
                return Shader::SolidColor(stops.back().color);
            case SpreadMode::Reflect:
            case SpreadMode::Repeat:
                // repeat and mirror are treated the same: the border colors are never visible,
                // but approximate the final color as infinite repetitions of the colors, so
                // it can be represented as the average color of the gradient.
                return Shader::SolidColor(average_gradient_color(stops));
        }
    }

    if (!transform.invert()) return std::nullopt;

    auto unit_ts = points_to_unit_ts(start, end);
    if (!unit_ts) return std::nullopt;

    auto g = std::make_shared<LinearGradient>();
    g->base = Gradient::new_(std::move(stops), mode, transform, *unit_ts);
    return Shader::LinearGradientShader(g);
}

// Port of linear_gradient.rs LinearGradient::push_stages.
bool LinearGradient::push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const {
    return base.push_stages(p, cs,
                            [](pipeline::RasterPipelineBuilder&) {},
                            [](pipeline::RasterPipelineBuilder&) {});
}

} // namespace tiny_skia
