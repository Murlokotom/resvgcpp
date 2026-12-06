// Port of usvg/src/text/flatten.rs

#include "text/flatten.hpp"

#include "text/cache.hpp"
#include "text/layout.hpp"

namespace usvg::text {

namespace {

/// Port of `resolve_rendering_mode`.
ShapeRendering resolve_rendering_mode(const Text& text) {
    switch (text.rendering_mode) {
        case TextRendering::OptimizeSpeed: return ShapeRendering::CrispEdges;
        case TextRendering::OptimizeLegibility:
        case TextRendering::GeometricPrecision: return ShapeRendering::GeometricPrecision;
    }
    return ShapeRendering::GeometricPrecision;
}

/// Port of `push_outline_paths`: flushes the accumulated builder into a `Path`
/// node and starts a fresh builder.
void push_outline_paths(const Span& span, tiny_skia_path::PathBuilder& builder,
                        std::vector<Node>& children_out, ShapeRendering rendering_mode,
                        tiny_skia_path::Transform abs_transform) {
    tiny_skia_path::PathBuilder moved =
        std::exchange(builder, tiny_skia_path::PathBuilder{});

    if (auto data = std::move(moved).finish()) {
        auto path = std::make_shared<Path>();
        path->visible = span.visible;
        path->fill = span.fill;
        path->stroke = span.stroke;
        path->paint_order = span.paint_order;
        path->rendering_mode = rendering_mode;
        path->data = std::make_shared<tiny_skia_path::Path>(std::move(*data));
        path->abs_transform = abs_transform;
        children_out.push_back(Node{path});
    }
}

} // namespace

std::optional<std::pair<Group, tiny_skia_path::NonZeroRect>> flatten(Text& text,
                                                                    FontCache& fonts) {
    std::vector<Node> children_out;

    const tiny_skia_path::Transform abs_transform = text.abs_transform;
    const ShapeRendering rendering_mode = resolve_rendering_mode(text);

    for (const auto& span : *text.layouted) {
        // Rust clones the decoration `Path` node and only overrides its
        // rendering mode; the decoration keeps the fill/stroke/paint-order of
        // the `text-decoration` declaration it came from.
        if (span.overline) {
            Path path = *span.overline;
            path.rendering_mode = rendering_mode;
            children_out.push_back(Node{std::make_shared<Path>(std::move(path))});
        }

        if (span.underline) {
            Path path = *span.underline;
            path.rendering_mode = rendering_mode;
            children_out.push_back(Node{std::make_shared<Path>(std::move(path))});
        }

        // Consecutive outline glyphs share one `Path`, which is the common case;
        // a non-outline glyph flushes the builder first.
        tiny_skia_path::PathBuilder span_builder;

        const std::vector<FontVariation> variations =
            with_optical_sizing(span.variations, span.font_optical_sizing, span.font_size.get());

        for (const auto& glyph : span.positioned_glyphs) {
            // COLR, SVG and bitmap glyphs are not ported: the corpus has none, and
            // `FontCache::colr`/`svg`/`raster` return `nullopt` for exactly the
            // fonts Rust returns `None` for (no COLR/CPAL/SVG/sbix tables).
            if (auto tree = fonts.colr(glyph.font, glyph.id, variations)) {
                Group group = Group::empty();
                group.transform = glyph.outline_transform();
                group.children.push_back(Node{tree->root});
                children_out.push_back(Node{std::make_shared<Group>(std::move(group))});
            } else if (auto node = fonts.svg(glyph.font, glyph.id)) {
                push_outline_paths(span, span_builder, children_out, rendering_mode,
                                   abs_transform);
                Group group = Group::empty();
                group.transform = glyph.transform();
                group.children.push_back(std::move(*node));
                children_out.push_back(Node{std::make_shared<Group>(std::move(group))});
            } else if (auto img = fonts.raster(glyph.font, glyph.id)) {
                push_outline_paths(span, span_builder, children_out, rendering_mode,
                                   abs_transform);
                // Port of `Glyph::cbdt_transform(x, y, pixels_per_em)`:
                // scale from strike pixels to font units, then shift the bottom-left
                // corner onto the text cursor. `is_sbix` is false for CBDT fonts.
                Group group = Group::empty();
                const float ppm = float(img->pixels_per_em);
                group.transform = glyph.transform().pre_concat(
                    tiny_skia_path::Transform::from_scale(
                        float(glyph.units_per_em) / ppm, float(glyph.units_per_em) / ppm));
                group.transform =
                    group.transform.pre_translate(float(img->x), -float(img->y));
                group.children.push_back(Node{std::make_shared<Image>(img->image)});
                children_out.push_back(Node{std::make_shared<Group>(std::move(group))});
            } else {
                auto outline = fonts.outline(glyph.font, glyph.id, variations);
                if (outline) {
                    if (auto transformed = outline->transform(glyph.outline_transform())) {
                        span_builder.push_path(*transformed);
                    }
                }
            }
        }

        push_outline_paths(span, span_builder, children_out, rendering_mode, abs_transform);

        if (span.line_through) {
            Path path = *span.line_through;
            path.rendering_mode = rendering_mode;
            children_out.push_back(Node{std::make_shared<Path>(std::move(path))});
        }
    }

    Group group = Group::empty();
    group.id = text.id;
    group.children = std::move(children_out);

    const auto stroke_bbox = group.stroke_bounding_box();
    if (!stroke_bbox) return std::nullopt;
    const auto nzr = tiny_skia_path::NonZeroRect::from_ltrb(
        stroke_bbox->left(), stroke_bbox->top(), stroke_bbox->right(), stroke_bbox->bottom());
    if (!nzr) return std::nullopt;
    return std::make_pair(std::move(group), *nzr);
}

} // namespace usvg::text
