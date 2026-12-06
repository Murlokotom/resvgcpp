// Port of resvg/crates/resvg/src/path.rs

#include "resvg/src/path.hpp"

#include <array>
#include <cmath>
#include <vector>

#include "painter.hpp"
#include "shaders/gradient.hpp"
#include "shaders/linear_gradient.hpp"
#include "shaders/radial_gradient.hpp"
#include "shaders/pattern.hpp"
#include "resvg/src/render.hpp"

namespace resvg::path {

namespace {

// Port of strict-num NormalizedF32::to_u8: ((v * 255.0 + 0.5) as u8).
inline uint8_t opacity_to_u8(float v) {
    float n = v * 255.0f + 0.5f;
    if (n < 0.0f) n = 0.0f;
    if (n > 255.0f) n = 255.0f;
    return static_cast<uint8_t>(n);
}

// Port of linear_rgb_stops helper functions.
using Rgba4 = std::array<float, 4>;

Rgba4 mix_rgba(const Rgba4& a, const Rgba4& b, float t) {
    Rgba4 out;
    for (int i = 0; i < 4; ++i) out[i] = a[i] + (b[i] - a[i]) * t;
    return out;
}

Rgba4 to_linear(const Rgba4& c) {
    auto f = [](float v) -> float {
        if (v <= 0.04045f) {
            return v / 12.92f;
        } else {
            return std::pow((v + 0.055f) / 1.055f, 2.4f);
        }
    };
    return {f(c[0]), f(c[1]), f(c[2]), c[3]};
}

Rgba4 to_srgb(const Rgba4& c) {
    auto f = [](float v) -> float {
        if (v <= 0.0031308f) {
            return v * 12.92f;
        } else {
            return 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
        }
    };
    return {f(c[0]), f(c[1]), f(c[2]), c[3]};
}

void split_linear_rgb(const Rgba4& a, const Rgba4& b,
                      float pos_a, float pos_b,
                      const Rgba4& c0, float t0,
                      const Rgba4& c1, float t1,
                      int depth, std::vector<std::pair<float, tiny_skia::Color>>& out) {
    constexpr int MAX_DEPTH = 8;
    constexpr float TOLERANCE = 0.5f / 255.0f;

    float t = (t0 + t1) / 2.0f;
    Rgba4 exact = to_srgb(mix_rgba(a, b, t));
    Rgba4 approx = mix_rgba(c0, c1, 0.5f);
    bool close = true;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(exact[i] - approx[i]) > TOLERANCE) { close = false; break; }
    }
    if (close || depth == MAX_DEPTH) {
        return;
    }

    split_linear_rgb(a, b, pos_a, pos_b, c0, t0, exact, t, depth + 1, out);
    if (auto color = tiny_skia::Color::from_rgba(exact[0], exact[1], exact[2], exact[3])) {
        out.emplace_back(pos_a + (pos_b - pos_a) * t, *color);
    }
    split_linear_rgb(a, b, pos_a, pos_b, exact, t, c1, t1, depth + 1, out);
}

// Port of linear_rgb_stops.
std::vector<std::pair<float, tiny_skia::Color>> linear_rgb_stops(
    const std::vector<std::pair<float, tiny_skia::Color>>& stops) {
    auto rgba = [](const tiny_skia::Color& c) -> Rgba4 {
        return {c.red() / 255.0f, c.green() / 255.0f, c.blue() / 255.0f, c.alpha() / 255.0f};
    };

    std::vector<std::pair<float, tiny_skia::Color>> out;
    out.reserve(stops.size());
    for (size_t i = 0; i + 1 < stops.size(); ++i) {
        const auto& s0 = stops[i];
        const auto& s1 = stops[i + 1];
        Rgba4 c0 = rgba(s0.second);
        Rgba4 c1 = rgba(s1.second);
        float pos0 = s0.first;
        float pos1 = s1.first;
        out.push_back(s0);
        if (pos0 < pos1) {
            Rgba4 l0 = to_linear(c0);
            Rgba4 l1 = to_linear(c1);
            split_linear_rgb(l0, l1, pos0, pos1, c0, 0.0f, c1, 1.0f, 0, out);
        }
    }
    if (!stops.empty()) {
        out.push_back(stops.back());
    }
    return out;
}

// Port of convert_base_gradient.
std::optional<std::pair<tiny_skia::SpreadMode, std::vector<tiny_skia::GradientStop>>>
convert_base_gradient(const usvg::BaseGradient& gradient, usvg::Opacity opacity) {
    tiny_skia::SpreadMode mode;
    switch (gradient.spread_method) {
        case usvg::SpreadMethod::Pad: mode = tiny_skia::SpreadMode::Pad; break;
        case usvg::SpreadMethod::Reflect: mode = tiny_skia::SpreadMode::Reflect; break;
        case usvg::SpreadMethod::Repeat: mode = tiny_skia::SpreadMode::Repeat; break;
        default: return std::nullopt;
    }

    std::vector<std::pair<float, tiny_skia::Color>> points;
    points.reserve(gradient.stops.size());
    for (const auto& stop : gradient.stops) {
        float alpha = stop.opacity.get() * opacity.get();
        uint8_t a8 = opacity_to_u8(alpha);
        tiny_skia::Color color = tiny_skia::Color::from_rgba8(
            stop.color.red, stop.color.green, stop.color.blue, a8);
        points.emplace_back(stop.offset.get(), color);
    }

    if (gradient.color_interpolation == usvg::ColorInterpolation::LinearRGB) {
        points = linear_rgb_stops(points);
    }

    std::vector<tiny_skia::GradientStop> stops;
    stops.reserve(points.size());
    for (auto& [offset, color] : points) {
        stops.push_back(tiny_skia::GradientStop::new_(offset, color));
    }

    return std::make_pair(mode, std::move(stops));
}

// Port of convert_linear_gradient.
std::optional<tiny_skia::Shader> convert_linear_gradient(const usvg::LinearGradient& gradient,
                                                         usvg::Opacity opacity) {
    auto base = convert_base_gradient(gradient.base, opacity);
    if (!base) return std::nullopt;

    return tiny_skia::LinearGradient::new_(
        tiny_skia::Point{gradient.x1, gradient.y1},
        tiny_skia::Point{gradient.x2, gradient.y2},
        std::move(base->second),
        base->first,
        gradient.base.transform);
}

// Port of convert_radial_gradient.
std::optional<tiny_skia::Shader> convert_radial_gradient(const usvg::RadialGradient& gradient,
                                                         usvg::Opacity opacity) {
    auto base = convert_base_gradient(gradient.base, opacity);
    if (!base) return std::nullopt;

    return tiny_skia::RadialGradient::new_(
        tiny_skia::Point{gradient.fx, gradient.fy},
        gradient.fr,
        tiny_skia::Point{gradient.cx, gradient.cy},
        gradient.r,
        std::move(base->second),
        base->first,
        gradient.base.transform);
}

// Port of render_pattern_pixmap.
std::optional<std::pair<tiny_skia::Pixmap, tiny_skia::Transform>> render_pattern_pixmap(
    const usvg::Pattern& pattern, const Context& ctx, tiny_skia::Transform transform) {
    tiny_skia::Transform ts2 = transform.pre_concat(pattern.transform);
    auto [psx, psy] = ts2.get_scale();

    const tiny_skia_path::NonZeroRect& rect = pattern.rect;
    int32_t iw = static_cast<int32_t>(std::llround(rect.width() * psx));
    int32_t ih = static_cast<int32_t>(std::llround(rect.height() * psy));
    if (iw <= 0 || ih <= 0) return std::nullopt;
    auto pixmap = tiny_skia::Pixmap::new_(static_cast<uint32_t>(iw), static_cast<uint32_t>(ih));
    if (!pixmap) return std::nullopt;

    float sx = static_cast<float>(pixmap->width()) / rect.width();
    float sy = static_cast<float>(pixmap->height()) / rect.height();
    tiny_skia::Transform pix_ts = tiny_skia::Transform::from_scale(sx, sy);
    Context pix_ctx{
        ctx.max_bbox,
        *tiny_skia_path::IntRect::from_xywh(0, 0, pixmap->width(), pixmap->height()),
    };
    tiny_skia::PixmapMut pix_mut = pixmap->as_mut();
    render_nodes(*pattern.root, pix_ctx, pix_ts, pix_mut);

    tiny_skia::Transform ts;
    ts = ts.pre_concat(pattern.transform);
    ts = ts.pre_translate(rect.x(), rect.y());
    ts = ts.pre_scale(1.0f / sx, 1.0f / sy);

    return std::make_pair(std::move(*pixmap), ts);
}

} // namespace

void render(const usvg::Path& path, tiny_skia::BlendMode blend_mode, const Context& ctx,
            tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    if (!path.visible) {
        return;
    }

    if (path.paint_order == usvg::PaintOrder::FillAndStroke) {
        fill_path(path, blend_mode, ctx, transform, pixmap);
        stroke_path(path, blend_mode, ctx, transform, pixmap);
    } else {
        stroke_path(path, blend_mode, ctx, transform, pixmap);
        fill_path(path, blend_mode, ctx, transform, pixmap);
    }
}

bool fill_path(const usvg::Path& path, tiny_skia::BlendMode blend_mode, const Context& ctx,
               tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    (void)ctx;
    if (!path.fill) return false;

    // Horizontal and vertical lines cannot be filled. Skip.
    if (path.data->bounds().width() == 0.0f || path.data->bounds().height() == 0.0f) {
        return false;
    }

    tiny_skia::FillRule rule = path.fill->rule == usvg::FillRule::NonZero
        ? tiny_skia::FillRule::Winding
        : tiny_skia::FillRule::EvenOdd;

    tiny_skia::Paint paint;
    // Rust hoists `pattern_pixmap` to function scope so the PixmapRef stays
    // alive until `fill_path` runs.
    std::optional<tiny_skia::Pixmap> pattern_pixmap;
    switch (path.fill->paint.kind) {
        case usvg::Paint::Kind::Color: {
            const usvg::Color& c = path.fill->paint.color;
            paint.set_color_rgba8(c.red, c.green, c.blue, opacity_to_u8(path.fill->opacity.get()));
            break;
        }
        case usvg::Paint::Kind::LinearGradient: {
            auto shader = convert_linear_gradient(*path.fill->paint.linear_gradient, path.fill->opacity);
            if (!shader) return false;
            paint.shader = std::move(*shader);
            break;
        }
        case usvg::Paint::Kind::RadialGradient: {
            auto shader = convert_radial_gradient(*path.fill->paint.radial_gradient, path.fill->opacity);
            if (!shader) return false;
            paint.shader = std::move(*shader);
            break;
        }
        case usvg::Paint::Kind::Pattern: {
            auto pp = render_pattern_pixmap(*path.fill->paint.pattern, ctx, transform);
            if (!pp) return false;
            pattern_pixmap = std::move(pp->first);
            paint.shader = tiny_skia::Pattern::new_(pattern_pixmap->as_ref(),
                                                    tiny_skia::SpreadMode::Repeat,
                                                    tiny_skia::FilterQuality::Bicubic,
                                                    path.fill->opacity.get(), pp->second);
            break;
        }
    }
    paint.anti_alias = usvg::shape_use_antialiasing(path.rendering_mode);
    paint.blend_mode = blend_mode;

    pixmap.fill_path(*path.data, paint, rule, transform, nullptr);
    return true;
}

bool stroke_path(const usvg::Path& path, tiny_skia::BlendMode blend_mode, const Context& ctx,
                 tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    (void)ctx;
    if (!path.stroke) return false;

    tiny_skia::Paint paint;
    // Rust hoists `pattern_pixmap` to function scope so the PixmapRef stays
    // alive until `stroke_path` runs.
    std::optional<tiny_skia::Pixmap> pattern_pixmap;
    switch (path.stroke->paint.kind) {
        case usvg::Paint::Kind::Color: {
            const usvg::Color& c = path.stroke->paint.color;
            paint.set_color_rgba8(c.red, c.green, c.blue, opacity_to_u8(path.stroke->opacity.get()));
            break;
        }
        case usvg::Paint::Kind::LinearGradient: {
            auto shader = convert_linear_gradient(*path.stroke->paint.linear_gradient, path.stroke->opacity);
            if (!shader) return false;
            paint.shader = std::move(*shader);
            break;
        }
        case usvg::Paint::Kind::RadialGradient: {
            auto shader = convert_radial_gradient(*path.stroke->paint.radial_gradient, path.stroke->opacity);
            if (!shader) return false;
            paint.shader = std::move(*shader);
            break;
        }
        case usvg::Paint::Kind::Pattern: {
            auto pp = render_pattern_pixmap(*path.stroke->paint.pattern, ctx, transform);
            if (!pp) return false;
            pattern_pixmap = std::move(pp->first);
            paint.shader = tiny_skia::Pattern::new_(pattern_pixmap->as_ref(),
                                                    tiny_skia::SpreadMode::Repeat,
                                                    tiny_skia::FilterQuality::Bicubic,
                                                    path.stroke->opacity.get(), pp->second);
            break;
        }
    }
    paint.anti_alias = usvg::shape_use_antialiasing(path.rendering_mode);
    paint.blend_mode = blend_mode;

    pixmap.stroke_path(*path.data, paint, path.stroke->to_tiny_skia(), transform, nullptr);
    return true;
}

} // namespace resvg::path
