// Port of resvg/crates/resvg/src/render.rs

#include "resvg/src/render.hpp"

#include "painter.hpp"
#include "../../tiny-skia-path/src/path_builder.hpp"
#include "shaders/pattern.hpp"
#include "resvg/src/path.hpp"
#include "resvg/src/clip.hpp"
#include "resvg/src/filter.hpp"
#include "resvg/src/mask.hpp"
#include "resvg/src/image.hpp"
#include "tree/text.hpp"

namespace resvg {

namespace {

// Port of render.rs render_layer.
std::optional<std::pair<tiny_skia::Pixmap, tiny_skia::IntRect>> render_layer(
    const usvg::Group& group, const Context& ctx, tiny_skia::Transform transform) {
    std::optional<tiny_skia_path::NonZeroRect> layer_bbox = group.layer_bounding_box();
    if (!layer_bbox) return std::nullopt;
    auto bbox = layer_bbox->transform(transform);
    if (!bbox) return std::nullopt;

    std::optional<tiny_skia_path::IntRect> ibbox;
    if (group.filters.empty()) {
        // Convert group bbox into an integer one, expanding each side outwards by 2px
        // to make sure that anti-aliased pixels would not be clipped.
        float bx = std::floor(bbox->x());
        float by = std::floor(bbox->y());
        float bw = std::ceil(bbox->width());
        float bh = std::ceil(bbox->height());
        // checked_sub(2) / checked_add(4) equivalents.
        if (bx < -2147483646.0f) return std::nullopt;
        ibbox = tiny_skia_path::IntRect::from_xywh(
            static_cast<int32_t>(bx) - 2, static_cast<int32_t>(by) - 2,
            static_cast<uint32_t>(bw) + 4, static_cast<uint32_t>(bh) + 4);
        // Additional overflow guards matching Rust checked arithmetic.
        if (bw + 4.0f > static_cast<float>(UINT32_MAX)) return std::nullopt;
    } else {
        // The bounding box for groups with filters is special and should not be
        // expanded by 2px, because it's already acting as a clipping region.
        float w = std::ceil(bbox->width());
        float h = std::ceil(bbox->height());
        if (w < 1.0f) w = 1.0f;
        if (h < 1.0f) h = 1.0f;
        auto fr = tiny_skia_path::IntRect::from_xywh(
            static_cast<int32_t>(std::floor(bbox->x())), static_cast<int32_t>(std::floor(bbox->y())),
            static_cast<uint32_t>(w), static_cast<uint32_t>(h));
        if (!fr) return std::nullopt;
        // Make sure our filter region is not bigger than 4x the canvas size.
        // Port of crate::geom::fit_to_rect(bbox, ctx.max_bbox).
        ibbox = fr->intersect(ctx.max_bbox);
        if (!ibbox) return std::nullopt;
    }

    // Without filters, every pixel of the layer only affects the same pixel of the target,
    // so the parts that don't contribute to the final image can be skipped.
    if (group.filters.empty()) {
        // Port of crate::geom::fit_to_rect(ibbox, ctx.needed_bbox).
        ibbox = ibbox->intersect(ctx.needed_bbox);
        if (!ibbox) return std::nullopt;
    }

    tiny_skia::Transform shift_ts;
    {
        // Original shift.
        float dx = bbox->x();
        float dy = bbox->y();

        // Account for subpixel positioned layers.
        dx -= bbox->x() - static_cast<float>(ibbox->x());
        dy -= bbox->y() - static_cast<float>(ibbox->y());

        shift_ts = tiny_skia::Transform::from_translate(-dx, -dy);
    }

    transform = shift_ts.pre_concat(transform);

    auto max_bbox = ctx.max_bbox.translate(static_cast<int32_t>(-ibbox->x()), static_cast<int32_t>(-ibbox->y()));
    if (!max_bbox) return std::nullopt;
    Context layer_ctx{
        *max_bbox,
        *tiny_skia_path::IntRect::from_xywh(0, 0, ibbox->width(), ibbox->height()),
    };

    auto sub_pixmap = tiny_skia::Pixmap::new_(ibbox->width(), ibbox->height());
    if (!sub_pixmap) return std::nullopt; // log::warn in Rust

    tiny_skia::PixmapMut sub_mut = sub_pixmap->as_mut();
    render_nodes(group, layer_ctx, transform, sub_mut);

    if (!group.filters.empty()) {
        for (const auto& filter : group.filters) {
            filter::apply(*filter, transform, *sub_pixmap);
        }
    }

    if (group.clip_path) {
        clip::apply(*group.clip_path, transform, *sub_pixmap);
    }

    if (group.mask) {
        mask::apply(*group.mask, layer_ctx, transform, *sub_pixmap);
    }

    return std::make_pair(std::move(*sub_pixmap), *ibbox);
}

// Port of render.rs render_group.
bool render_group(const usvg::Group& group, const Context& ctx,
                  tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    transform = transform.pre_concat(group.transform);

    if (!group.should_isolate()) {
        render_nodes(group, ctx, transform, pixmap);
        return true;
    }

    tiny_skia::Transform rest;
    if (!group.filters.empty()) {
        float sx = std::hypot(transform.sx, transform.ky);
        float sy = std::hypot(transform.kx, transform.sy);
        rest = tiny_skia::Transform::from_row(
            transform.sx / sx, transform.ky / sx,
            transform.kx / sy, transform.sy / sy,
            0.0f, 0.0f);
    }
    auto inv_rest = rest.invert();
    if (!inv_rest) return false;

    auto max_rect = ctx.max_bbox.to_rect().transform(*inv_rest);
    auto needed_rect = ctx.needed_bbox.to_rect().transform(*inv_rest);
    if (!max_rect || !needed_rect) return false;
    auto max_round = max_rect->round_out();
    auto needed_round = needed_rect->round_out();
    if (!max_round || !needed_round) return false;

    Context layer_ctx{
        *max_round,
        *needed_round,
    };
    auto layer = render_layer(group, layer_ctx, inv_rest->pre_concat(transform));
    if (!layer) return false;

    tiny_skia::Paint paint;
    paint.shader = tiny_skia::Pattern::new_(layer->first.as_ref(), tiny_skia::SpreadMode::Pad,
                                            tiny_skia::FilterQuality::Bilinear,
                                            group.opacity.get(),
                                            tiny_skia::Transform::from_translate(
                                                static_cast<float>(layer->second.x()),
                                                static_cast<float>(layer->second.y())));
    paint.blend_mode = convert_blend_mode(group.blend_mode);
    paint.anti_alias = true;

    tiny_skia_path::Rect rect = layer->second.to_rect();
    auto path = tiny_skia::PathBuilder::from_rect(rect);
    pixmap.fill_path(path, paint, tiny_skia::FillRule::Winding, rest, nullptr);

    return true;
}

} // namespace

void render_nodes(const usvg::Group& parent, const Context& ctx,
                  tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    for (const auto& node : parent.children) {
        render_node(node, ctx, transform, pixmap);
    }
}

void render_node(const usvg::Node& node, const Context& ctx,
                 tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    if (auto* group = std::get_if<std::shared_ptr<usvg::Group>>(&node.v)) {
        render_group(**group, ctx, transform, pixmap);
    } else if (auto* path = std::get_if<std::shared_ptr<usvg::Path>>(&node.v)) {
        path::render(**path, tiny_skia::BlendMode::SourceOver, ctx, transform, pixmap);
    } else if (auto* img = std::get_if<std::shared_ptr<usvg::Image>>(&node.v)) {
        image::render(**img, transform, pixmap);
    } else if (auto* text = std::get_if<std::shared_ptr<usvg::Text>>(&node.v)) {
        render_group(*(*text)->flattened, ctx, transform, pixmap);
    }
}

tiny_skia::BlendMode convert_blend_mode(usvg::BlendMode mode) {
    switch (mode) {
        case usvg::BlendMode::Normal: return tiny_skia::BlendMode::SourceOver;
        case usvg::BlendMode::Multiply: return tiny_skia::BlendMode::Multiply;
        case usvg::BlendMode::Screen: return tiny_skia::BlendMode::Screen;
        case usvg::BlendMode::Overlay: return tiny_skia::BlendMode::Overlay;
        case usvg::BlendMode::Darken: return tiny_skia::BlendMode::Darken;
        case usvg::BlendMode::Lighten: return tiny_skia::BlendMode::Lighten;
        case usvg::BlendMode::ColorDodge: return tiny_skia::BlendMode::ColorDodge;
        case usvg::BlendMode::ColorBurn: return tiny_skia::BlendMode::ColorBurn;
        case usvg::BlendMode::HardLight: return tiny_skia::BlendMode::HardLight;
        case usvg::BlendMode::SoftLight: return tiny_skia::BlendMode::SoftLight;
        case usvg::BlendMode::Difference: return tiny_skia::BlendMode::Difference;
        case usvg::BlendMode::Exclusion: return tiny_skia::BlendMode::Exclusion;
        case usvg::BlendMode::Hue: return tiny_skia::BlendMode::Hue;
        case usvg::BlendMode::Saturation: return tiny_skia::BlendMode::Saturation;
        case usvg::BlendMode::Color: return tiny_skia::BlendMode::Color;
        case usvg::BlendMode::Luminosity: return tiny_skia::BlendMode::Luminosity;
        case usvg::BlendMode::PlusLighter: return tiny_skia::BlendMode::Plus;
    }
    return tiny_skia::BlendMode::SourceOver;
}

// Port of lib.rs max_filter_bbox.
static tiny_skia::IntRect max_filter_bbox(uint32_t width, uint32_t height) {
    // Rust: IntRect::from_xywh(-2*w, -2*h, 5*w, 5*h) with saturating arithmetic.
    int64_t x = -2LL * static_cast<int64_t>(width);
    int64_t y = -2LL * static_cast<int64_t>(height);
    int64_t w = 5LL * static_cast<int64_t>(width);
    int64_t h = 5LL * static_cast<int64_t>(height);
    if (x < INT32_MIN) x = INT32_MIN;
    if (y < INT32_MIN) y = INT32_MIN;
    if (w > INT32_MAX) w = INT32_MAX;
    if (h > INT32_MAX) h = INT32_MAX;
    if (auto r = tiny_skia_path::IntRect::from_xywh(
            static_cast<int32_t>(x), static_cast<int32_t>(y),
            static_cast<uint32_t>(w), static_cast<uint32_t>(h))) {
        return *r;
    }
    return *tiny_skia_path::IntRect::from_ltrb(INT32_MIN / 2, INT32_MIN / 2, INT32_MAX / 2, INT32_MAX / 2);
}

void render(const usvg::Tree& tree, tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    Context ctx{
        max_filter_bbox(pixmap.width(), pixmap.height()),
        *tiny_skia_path::IntRect::from_xywh(0, 0, pixmap.width(), pixmap.height()),
    };
    render_nodes(*tree.root, ctx, transform, pixmap);
}

// Port of lib.rs render_node.
bool render_node(const usvg::Node& node, tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    auto bbox = usvg::Group::node_abs_layer_bounding_box(node);
    if (!bbox) return false;

    Context ctx{
        max_filter_bbox(pixmap.width(), pixmap.height()),
        *tiny_skia_path::IntRect::from_xywh(0, 0, pixmap.width(), pixmap.height()),
    };

    transform = transform.pre_translate(-bbox->x(), -bbox->y());

    render_node(node, ctx, transform, pixmap);

    return true;
}

} // namespace resvg
