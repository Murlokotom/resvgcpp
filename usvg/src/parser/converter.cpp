// Port of resvg/crates/usvg/src/parser/converter.rs

#include "parser/converter.hpp"

#include <cmath>
#include <string>
#include <algorithm>
#include <charconv>
#include <functional>

#include "parser/mod.hpp" // ErrorKind (usvg::Error)

#include "color.hpp"
#include "length.hpp"
#include "svgtypes/src/transform.hpp"
#include "svgtypes/src/transform_origin.hpp"
#include "svgtypes/src/viewbox.hpp"
#include "tiny-skia-path/src/floating_point.hpp"
#include "tiny-skia-path/src/path_builder.hpp"
#include "tiny-skia-path/src/rect.hpp"
#include "tiny-skia-path/src/transform.hpp"
#include "parser/units.hpp"
#include "parser/shapes.hpp"
#include "parser/style.hpp"
#include "parser/paint_server.hpp"
#include "parser/marker.hpp"
#include "parser/clippath.hpp"
#include "parser/mask.hpp"
#include "parser/filter.hpp"
#include "parser/image.hpp"
#include "parser/use_node.hpp"
#include "parser/switch.hpp"
#include "parser/text.hpp"
#include "text/cache.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/paint.hpp"
#include "svgtypes/src/paint_order.hpp"

namespace usvg::parser::converter {

namespace {

// Rust: SvgNode helpers (converter.rs impl SvgNode).

// FromValue for Opacity: percent -> /100, unitless -> clamp; other units fail.
static bool parse_opacity_value(std::string_view value, Opacity& out) {
    auto l = svgtypes::length_from_str(value);
    if (!l.is_ok()) return false;
    const svgtypes::Length& length = l.unwrap();
    if (length.unit == svgtypes::LengthUnit::Percent) {
        out.value = tiny_skia_path::NormalizedF32::new_clamped(static_cast<float>(length.number) / 100.0f).get();
        return true;
    }
    if (length.unit == svgtypes::LengthUnit::None) {
        out.value = tiny_skia_path::NormalizedF32::new_clamped(static_cast<float>(length.number)).get();
        return true;
    }
    return false;
}

// FromValue for Transform: invalid transform falls back to identity.
// Port of usvg svgtree FromValue for Transform: a value that parses but is not
// `Transform::is_valid()` (non-finite, or a degenerate/nearly-zero scale)
// becomes the identity matrix.
static std::optional<tiny_skia_path::Transform> parse_transform_value(std::string_view value) {
    auto ts = svgtypes::transform_from_str(value);
    if (!ts.is_ok()) return std::nullopt;
    const auto& t = ts.unwrap();
    tiny_skia_path::Transform out = tiny_skia_path::Transform::from_row(
        static_cast<float>(t.a), static_cast<float>(t.b), static_cast<float>(t.c),
        static_cast<float>(t.d), static_cast<float>(t.e), static_cast<float>(t.f));
    if (!out.is_valid()) return tiny_skia_path::Transform::identity();
    return out;
}

// Port of converter.rs SvgNode::has_valid_transform.
bool has_valid_transform(const svgtree::Node& node, svgtree::AId aid) {
    // Do not use attribute::<Transform>, because it will always return a valid transform.
    auto attr = node.attribute(aid);
    if (!attr) return true;

    auto ts = svgtypes::transform_from_str(*attr);
    if (!ts.is_ok()) return true; // parse error -> valid (Rust returns true)

    const auto& t = ts.unwrap();
    tiny_skia_path::Transform ts_out = tiny_skia_path::Transform::from_row(
        static_cast<float>(t.a), static_cast<float>(t.b), static_cast<float>(t.c),
        static_cast<float>(t.d), static_cast<float>(t.e), static_cast<float>(t.f));
    return ts_out.is_valid();
}

// Port of converter.rs convert_path (subset: no markers; paint servers via style module).
static void convert_path_node(const svgtree::Node& node, std::shared_ptr<tiny_skia_path::Path> data,
                              State& state, Cache& cache, Group& parent) {
    if (!data || data->len() < 2) return; // debug_assert in Rust

    // v0.51.0 (bb15b793): hidden shapes do not contribute to the bounding box
    // that an `objectBoundingBox` clip path is resolved against, so they are
    // dropped before any paint is resolved. The visibility lookup therefore
    // comes first, unlike in v0.50.
    // visibility default is Visible
    usvg::Visibility visibility = usvg::Visibility::Visible;
    if (auto v = node.find_attribute(svgtree::AId::Visibility)) {
        if (*v == "hidden") visibility = usvg::Visibility::Hidden;
        else if (*v == "collapse") visibility = usvg::Visibility::Collapse;
    }
    if (state.parent_clip_path != nullptr && visibility != usvg::Visibility::Visible) {
        return;
    }

    bool has_bbox = data->bounds().width() > 0.0f && data->bounds().height() > 0.0f;
    auto fill = usvg::parser::style::resolve_fill(node, has_bbox, state, cache);
    auto stroke = usvg::parser::style::resolve_stroke(node, has_bbox, state, cache);

    bool visible = visibility == usvg::Visibility::Visible;

    usvg::ShapeRendering rendering_mode = state.opt->shape_rendering;
    if (auto rm = node.find_attribute(svgtree::AId::ShapeRendering)) {
        if (*rm == "optimizeSpeed") rendering_mode = usvg::ShapeRendering::OptimizeSpeed;
        else if (*rm == "crispEdges") rendering_mode = usvg::ShapeRendering::CrispEdges;
        else if (*rm == "auto" || *rm == "geometricPrecision") rendering_mode = usvg::ShapeRendering::GeometricPrecision;
    }

    usvg::PaintOrder paint_order = usvg::PaintOrder::FillAndStroke;
    svgtypes::PaintOrder raw_paint_order = svgtypes::PaintOrder::from_str("");
    if (auto po = node.find_attribute(svgtree::AId::PaintOrder)) {
        // Port of converter.rs: the attribute is parsed into svgtypes::PaintOrder
        // (which normalizes and rejects duplicates/trailing data by falling back
        // to the default order), then mapped to the two-valued usvg order.
        raw_paint_order = svgtypes::PaintOrder::from_str(*po);
        if (raw_paint_order.order[0] == svgtypes::PaintOrderKind::Stroke ||
            (raw_paint_order.order[0] == svgtypes::PaintOrderKind::Markers &&
             raw_paint_order.order[1] == svgtypes::PaintOrderKind::Stroke)) {
            paint_order = usvg::PaintOrder::StrokeAndFill;
        }
    }

    tiny_skia_path::Transform path_transform = parent.abs_transform;

    // If a path doesn't have a fill or a stroke then it's invisible.
    if (!fill && !stroke) visible = false;

    if (fill) {
        // Port of converter.rs: ContextElement::PathNode paint processing.
        if (fill->context_element && *fill->context_element == usvg::ContextElement::PathNode &&
            state.context_path) {
            auto [context_transform, context_bbox] = *state.context_path;
            usvg::parser::paint_server::process_paint(
                fill->paint, true, context_transform,
                context_bbox ? std::make_optional(context_bbox->to_rect()) : std::nullopt,
                path_transform, std::make_optional(data->bounds()), cache);
            fill->context_element = std::nullopt;
        }
    }

    if (stroke) {
        usvg::parser::style::calibrate_path_dashes(node, *data, *stroke);
        if (stroke->context_element && *stroke->context_element == usvg::ContextElement::PathNode &&
            state.context_path) {
            auto [context_transform, context_bbox] = *state.context_path;
            usvg::parser::paint_server::process_paint(
                stroke->paint, true, context_transform,
                context_bbox ? std::make_optional(context_bbox->to_rect()) : std::nullopt,
                path_transform, std::make_optional(data->bounds()), cache);
            stroke->context_element = std::nullopt;
        }
    }

    auto p = std::make_shared<Path>();
    p->id = std::string(node.element_id());
    p->visible = visible;
    p->fill = fill;
    p->stroke = stroke;
    p->paint_order = paint_order;
    p->rendering_mode = rendering_mode;
    p->data = data;
    p->abs_transform = path_transform;

    // Port of converter.rs: markers are converted before the path is emitted,
    // and the raw paint order decides how the path and the marker group are
    // interleaved (the path may be split into a fill-only and a stroke-only
    // copy). `raw_paint_order` is the parsed svgtypes order, not the two-valued
    // usvg PaintOrder.
    std::shared_ptr<Group> markers_node;
    if (usvg::parser::marker::is_valid(node) && visibility == usvg::Visibility::Visible) {
        auto marker_group = std::make_shared<Group>();
        marker_group->abs_transform = parent.abs_transform;

        State marker_state = state;
        auto bbox = data->compute_tight_bounds();
        if (bbox) {
            marker_state.context_path = std::make_pair(
                path_transform, bbox->to_non_zero_rect());
        } else {
            marker_state.context_path = std::make_pair(path_transform, std::nullopt);
        }
        // Rust re-clones fill/stroke with `context_element = PathNode` set, so
        // the marker contents resolve `context-fill`/`context-stroke`.
        auto fill_ctx = fill;
        if (fill_ctx) fill_ctx->context_element = usvg::ContextElement::PathNode;
        auto stroke_ctx = stroke;
        if (stroke_ctx) stroke_ctx->context_element = usvg::ContextElement::PathNode;
        marker_state.context_element = std::make_pair(fill_ctx, stroke_ctx);

        usvg::parser::marker::convert(node, *data, marker_state, cache, *marker_group);
        if (marker_group->has_children()) markers_node = marker_group;
    }

    // Port of converter.rs append_single_paint_path.
    auto append_single_paint_path = [&parent](svgtypes::PaintOrderKind kind,
                                              const std::shared_ptr<Path>& path) {
        switch (kind) {
            case svgtypes::PaintOrderKind::Fill: {
                if (path->fill) {
                    auto fill_path = std::make_shared<Path>(*path);
                    fill_path->stroke = std::nullopt;
                    fill_path->id.clear();
                    parent.children.push_back(Node{fill_path});
                }
                break;
            }
            case svgtypes::PaintOrderKind::Stroke: {
                if (path->stroke) {
                    auto stroke_path = std::make_shared<Path>(*path);
                    stroke_path->fill = std::nullopt;
                    stroke_path->id.clear();
                    parent.children.push_back(Node{stroke_path});
                }
                break;
            }
            default:
                break;
        }
    };

    const auto& order = raw_paint_order.order;
    if (markers_node && order[0] == svgtypes::PaintOrderKind::Markers) {
        parent.children.push_back(Node{markers_node});
        parent.children.push_back(Node{std::make_shared<Path>(*p)});
    } else if (markers_node && order[1] == svgtypes::PaintOrderKind::Markers) {
        append_single_paint_path(order[0], p);
        parent.children.push_back(Node{markers_node});
        append_single_paint_path(order[2], p);
    } else if (markers_node && order[2] == svgtypes::PaintOrderKind::Markers) {
        parent.children.push_back(Node{std::make_shared<Path>(*p)});
        parent.children.push_back(Node{markers_node});
    } else {
        parent.children.push_back(Node{p});
    }
}

} // namespace

// Port of converter.rs convert_children (pub(crate) in Rust; also used by marker.cpp).
void convert_children(const svgtree::Node& parent_node, State& state, Cache& cache, Group& parent);

// Port of converter.rs SvgNode::resolve_transform.
// (C++ deviation: a free function here, an SvgNode method in Rust; defined outside
// the anonymous namespace because it's used by use_node.cpp and clippath.cpp.)
tiny_skia_path::Transform resolve_transform(const svgtree::Node& node, svgtree::AId transform_aid,
                                            const State& state) {
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    if (auto a = node.attribute(transform_aid)) {
        if (auto ts = parse_transform_value(*a)) transform = *ts;
    }

    // Port of converter.rs resolve_transform transform-origin handling.
    std::optional<svgtypes::TransformOrigin> transform_origin;
    if (auto to = node.attribute(svgtree::AId::TransformOrigin)) {
        auto parsed = svgtypes::transform_origin_from_str(*to);
        if (auto v = std::get_if<svgtypes::TransformOrigin>(&parsed)) transform_origin = *v;
    }
    if (!transform_origin) {
        // The root SVG uses the CSS initial origin; other SVG elements use (0, 0).
        bool is_root_svg = node.has_tag_name(svgtree::EId::Svg) && node.parent_element().is_null();
        if (is_root_svg) {
            transform_origin = svgtypes::TransformOrigin::new_(
                svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent),
                svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent),
                svgtypes::Length::zero());
        }
    }

    if (transform_origin) {
        float dx = units::convert_length(transform_origin->x_offset, node, svgtree::AId::Width,
                                         usvg::Units::UserSpaceOnUse, state);
        float dy = units::convert_length(transform_origin->y_offset, node, svgtree::AId::Height,
                                         usvg::Units::UserSpaceOnUse, state);
        transform = tiny_skia_path::Transform::identity()
            .pre_translate(dx, dy)
            .pre_concat(transform)
            .pre_translate(-dx, -dy);
    }

    return transform;
}

// Port of converter.rs convert_group (subset: no mask/filter yet).
std::shared_ptr<Group> convert_group_with_overrides(const svgtree::Node& node, const State& state,
                                                    bool force, Cache& cache,
                                                    Group& parent,
                                                    const std::function<void(Group&)>& collect_children) {
    // A clipPath child cannot have an opacity.
    Opacity opacity = Opacity::one();
    if (!state.parent_clip_path) {
        // Port of converter.rs: `node.attribute::<Opacity>(AId::Opacity)`.
        if (auto o = node.attribute(svgtree::AId::Opacity)) {
            parse_opacity_value(*o, opacity);
        }
    }

    // Port of converter.rs convert_group: `attribute`, not `find_attribute`. The
    // `mix-blend-mode` / `isolation` properties are non-inheritable and the
    // `style` attribute is already folded into this node, so an ancestor's value
    // must not leak down (that would apply the blend to every descendant).
    bool is_root_svg = node.has_tag_name(svgtree::EId::Svg) && node.parent_element().is_null();
    Transform transform = is_root_svg ? Transform::identity() : resolve_transform(node, svgtree::AId::Transform, state);

    usvg::BlendMode blend_mode = usvg::BlendMode::Normal;
    if (auto bm = node.attribute(svgtree::AId::MixBlendMode)) {
        if (*bm == "multiply") blend_mode = usvg::BlendMode::Multiply;
        else if (*bm == "screen") blend_mode = usvg::BlendMode::Screen;
        else if (*bm == "overlay") blend_mode = usvg::BlendMode::Overlay;
        else if (*bm == "darken") blend_mode = usvg::BlendMode::Darken;
        else if (*bm == "lighten") blend_mode = usvg::BlendMode::Lighten;
        else if (*bm == "color-dodge") blend_mode = usvg::BlendMode::ColorDodge;
        else if (*bm == "color-burn") blend_mode = usvg::BlendMode::ColorBurn;
        else if (*bm == "hard-light") blend_mode = usvg::BlendMode::HardLight;
        else if (*bm == "soft-light") blend_mode = usvg::BlendMode::SoftLight;
        else if (*bm == "difference") blend_mode = usvg::BlendMode::Difference;
        else if (*bm == "exclusion") blend_mode = usvg::BlendMode::Exclusion;
        else if (*bm == "hue") blend_mode = usvg::BlendMode::Hue;
        else if (*bm == "saturation") blend_mode = usvg::BlendMode::Saturation;
        else if (*bm == "color") blend_mode = usvg::BlendMode::Color;
        else if (*bm == "luminosity") blend_mode = usvg::BlendMode::Luminosity;
        else if (*bm == "plus-lighter") blend_mode = usvg::BlendMode::PlusLighter;
    }
    bool isolate = false;
    if (auto iso = node.attribute(svgtree::AId::Isolation)) isolate = (*iso == "isolate");

    // Nodes generated by markers must not have an ID. Otherwise we would have duplicates.
    bool is_g_or_use = node.has_tag_name(svgtree::EId::G) || node.has_tag_name(svgtree::EId::Use);
    std::string id;
    if (is_g_or_use && !state.inside_marker) id = std::string(node.element_id());

    auto g = std::make_shared<Group>();
    g->id = id;
    g->transform = transform;
    g->abs_transform = parent.abs_transform.pre_concat(transform);
    g->opacity = opacity;
    g->blend_mode = blend_mode;
    g->isolate = isolate;

    collect_children(*g);

    // Port of converter.rs convert_group: clip-path, then mask, then filter
    // resolution (in that order, before the `required` check).
    auto object_bbox = [&g]() -> std::optional<NonZeroRect> {
        if (auto r = g->bounding_box()) return r->to_non_zero_rect();
        return std::nullopt;
    };

    // `mask` and `filter` cannot be set on `clipPath` children.
    // But `clip-path` can.

    // Port of `attribute::<SvgNode>(aid)` for the `none`-initial-value links:
    // an absent attribute, `none`, a malformed FuncIRI or a missing element all
    // yield "no link" (no error), while a resolved link that fails to convert
    // invalidates the whole element.
    auto link_attribute = [](const svgtree::Node& n, svgtree::AId aid) -> svgtree::Node {
        auto value = n.attribute(aid);
        // `clip-path` and `mask` have an initial value of `none`, so
        // `attribute()` yields None for it.
        if (!value || *value == "none") return svgtree::Node();
        auto iri = svgtypes::FuncIRI::from_str(*value);
        if (!iri.is_ok()) return svgtree::Node();
        return n.document()->element_by_id(iri.unwrap().value);
    };

    std::shared_ptr<ClipPath> clip_path;
    if (svgtree::Node link = link_attribute(node, svgtree::AId::ClipPath); !link.is_null()) {
        // v0.51.0 (003d2fe6): a `clip-path` may only reference a `<clipPath>`.
        // A dangling reference to anything else is ignored, not an error.
        if (link.tag_name() != svgtree::EId::ClipPath) {
            clip_path = nullptr;
        } else {
            clip_path = usvg::parser::clippath::convert(link, state, object_bbox, cache);
            if (!clip_path) return nullptr;
        }
    }

    std::shared_ptr<Mask> mask;
    if (!state.parent_clip_path) {
        if (svgtree::Node link = link_attribute(node, svgtree::AId::Mask); !link.is_null()) {
            mask = usvg::parser::mask::convert(link, state, object_bbox, cache);
            if (!mask) return nullptr;
        }
    }

    std::vector<std::shared_ptr<Filter>> filters;
    if (!state.parent_clip_path) {
        if (auto f = node.attribute(svgtree::AId::Filter); f && *f == "none") {
            // Do nothing.
        } else if (node.has_attribute(svgtree::AId::Filter)) {
            auto converted = usvg::parser::filter::convert(node, state, object_bbox(), cache);
            if (converted) {
                filters = std::move(*converted);
            } else {
                // A filter that is not a link or a filter with a link to a non
                // existing element: unlike `clip-path` and `mask`, the whole
                // element has to be ignored.
                return nullptr;
            }
        }
    }

    bool required = !approx_zero_ulps(opacity.get() - 1.0f, 4)
        || clip_path != nullptr
        || mask != nullptr
        || !filters.empty()
        || !transform.is_identity()
        || blend_mode != usvg::BlendMode::Normal
        || isolate
        || is_g_or_use
        || force;

    if (!required) {
        for (auto& child : g->children) parent.children.push_back(child);
        return nullptr;
    }

    g->clip_path = clip_path;
    g->mask = mask;
    g->filters = std::move(filters);

    return g;
}

// Port of converter.rs convert_element.
void convert_element(const svgtree::Node& node, State& state, Cache& cache, Group& parent) {
    auto tag_name = node.tag_name();
    if (!tag_name) return;

    // Rust: is_graphic() || G | Switch | Svg
    bool is_graphic = false;
    switch (*tag_name) {
        case svgtree::EId::Rect:
        case svgtree::EId::Circle:
        case svgtree::EId::Ellipse:
        case svgtree::EId::Line:
        case svgtree::EId::Polyline:
        case svgtree::EId::Polygon:
        case svgtree::EId::Path:
        case svgtree::EId::Text:
        case svgtree::EId::Image:
        case svgtree::EId::Use:
            is_graphic = true;
            break;
        default: break;
    }
    if (!is_graphic && !(*tag_name == svgtree::EId::G || *tag_name == svgtree::EId::Switch || *tag_name == svgtree::EId::Svg)) {
        return;
    }

    if (!is_visible_element(node, *state.opt)) return;

    if (*tag_name == svgtree::EId::Use) {
        usvg::parser::use_node::convert(node, state, cache, parent);
        return;
    }

    if (*tag_name == svgtree::EId::Switch) {
        switch_::convert(node, state, cache, parent);
        return;
    }

    // A nested `svg` is handled just like `use`: it must not be wrapped in an
    // additional `convert_group`, otherwise its `transform` (and other group
    // properties) would be applied twice, since `convert_svg`
    // already creates its own group. The outermost `svg` (no parent element)
    // is intentionally not handled here - it's processed directly in
    // `convert_doc`.
    if (*tag_name == svgtree::EId::Svg && !node.parent_element().is_null()) {
        usvg::parser::use_node::convert_svg(node, state, cache, parent);
        return;
    }

    // Rust: convert_group wraps everything except use/switch/nested-svg.
    auto g = convert_group_with_overrides(node, state, false, cache, parent, [&](Group& gm) {
        switch (*tag_name) {
            case svgtree::EId::Rect:
            case svgtree::EId::Circle:
            case svgtree::EId::Ellipse:
            case svgtree::EId::Line:
            case svgtree::EId::Polyline:
            case svgtree::EId::Polygon:
            case svgtree::EId::Path: {
                if (auto path = shapes::convert(node, state)) {
                    convert_path_node(node, path, state, cache, gm);
                }
                break;
            }
            case svgtree::EId::Svg:
                convert_children(node, state, cache, gm);
                break;
            case svgtree::EId::G:
                convert_children(node, state, cache, gm);
                break;
            case svgtree::EId::Image:
                usvg::parser::image::convert(node, state, cache, gm);
                break;
            case svgtree::EId::Text:
                text::convert(node, state, cache, gm);
                break;
            default:
                break;
        }
    });
    if (g) {
        parent.children.push_back(Node{g});
    }
}

// Port of converter.rs SvgNode::try_convert_length (pub(crate) in Rust; exposed
// for text.cpp). Defined outside the anonymous namespace above so the exported
// declaration in converter.hpp refers to this entity.
std::optional<float> try_convert_length(const svgtree::Node& node, svgtree::AId aid,
                                        Units object_units, const State& state) {
    auto a = node.attribute(aid);
    if (!a) return std::nullopt;
    auto l = svgtypes::length_from_str(*a);
    if (!l.is_ok()) return std::nullopt;
    return units::convert_length(l.unwrap(), node, aid, object_units, state);
}

// Port of converter.rs SvgNode::is_visible_element (pub(crate) in Rust; exposed
// for text.cpp). See the note on `try_convert_length` above.
bool is_visible_element(const svgtree::Node& node, const Options& opt) {
    auto d = node.attribute(svgtree::AId::Display);
    if (d && *d == "none") return false;
    if (!has_valid_transform(node, svgtree::AId::Transform)) return false;
    if (!switch_::is_condition_passed(node, opt)) return false;
    return true;
}

// Port of converter.rs convert_children (pub(crate) in Rust; used by marker.cpp too).
void convert_children(const svgtree::Node& parent_node, State& state, Cache& cache, Group& parent) {
    for (auto child = parent_node.first_child(); !child.is_null(); child = child.next_sibling()) {
        if (child.is_element()) convert_element(child, state, cache, parent);
    }
}

// Port of converter.rs convert_clip_path_elements_impl.
static void convert_clip_path_elements_impl(svgtree::EId tag_name, const svgtree::Node& node,
                                            State& state, Cache& cache, Group& parent) {
    switch (tag_name) {
        case svgtree::EId::Rect:
        case svgtree::EId::Circle:
        case svgtree::EId::Ellipse:
        case svgtree::EId::Polyline:
        case svgtree::EId::Polygon:
        case svgtree::EId::Path: {
            if (auto path = shapes::convert(node, state)) {
                convert_path_node(node, path, state, cache, parent);
            }
            break;
        }
        case svgtree::EId::Text:
            text::convert(node, state, cache, parent);
            break;
        default:
            // log::warn!("'{}' is no a valid 'clip-path' child.", tag_name);
            break;
    }
}

// Port of converter.rs convert_clip_path_elements.
void convert_clip_path_elements(const svgtree::Node& clip_node, State& state, Cache& cache,
                                Group& parent) {
    for (const svgtree::Node& node : clip_node.children()) {
        auto tag_name = node.tag_name();
        if (!tag_name) continue;

        // Rust: tag_name.is_graphic()
        bool is_graphic = false;
        switch (*tag_name) {
            case svgtree::EId::Rect:
            case svgtree::EId::Circle:
            case svgtree::EId::Ellipse:
            case svgtree::EId::Line:
            case svgtree::EId::Polyline:
            case svgtree::EId::Polygon:
            case svgtree::EId::Path:
            case svgtree::EId::Text:
            case svgtree::EId::Image:
            case svgtree::EId::Use:
                is_graphic = true;
                break;
            default: break;
        }
        if (!is_graphic) continue;

        if (!is_visible_element(node, *state.opt)) continue;

        if (*tag_name == svgtree::EId::Use) {
            usvg::parser::use_node::convert(node, state, cache, parent);
            continue;
        }

        auto g = convert_group_with_overrides(node, state, false, cache, parent, [&](Group& gm) {
            convert_clip_path_elements_impl(*tag_name, node, state, cache, gm);
        });
        if (g) {
            parent.children.push_back(Node{g});
        }
    }
}

// Port of converter.rs resolve_svg_size (subset; no restore_viewbox bbox calc yet).
static std::optional<tiny_skia_path::Size> resolve_svg_size(const svgtree::Node& svg, const Options& opt,
                                                            State& state, bool& restore_viewbox) {
    const svgtypes::Length def = svgtypes::Length::new_(100.0, svgtypes::LengthUnit::Percent);

    svgtypes::Length width = def;
    svgtypes::Length height = def;
    if (auto wa = svg.attribute(svgtree::AId::Width)) {
        auto l = svgtypes::length_from_str(*wa);
        if (l.is_ok()) width = l.unwrap();
    }
    if (auto ha = svg.attribute(svgtree::AId::Height)) {
        auto l = svgtypes::length_from_str(*ha);
        if (l.is_ok()) height = l.unwrap();
    }

    std::optional<svgtypes::ViewBox> view_box;
    if (auto vb = svg.attribute(svgtree::AId::ViewBox)) {
        auto parsed = svgtypes::viewbox_from_str(*vb);
        if (auto v = std::get_if<svgtypes::ViewBox>(&parsed)) view_box = *v;
    }

    restore_viewbox = false;
    if ((width.unit == svgtypes::LengthUnit::Percent || height.unit == svgtypes::LengthUnit::Percent) && !view_box) {
        // Apply the percentages to the fallback size.
        if (width.unit == svgtypes::LengthUnit::Percent) {
            width = svgtypes::Length::new_(
                (width.number / 100.0) * static_cast<double>(opt.default_size.width()),
                svgtypes::LengthUnit::None);
        }
        if (height.unit == svgtypes::LengthUnit::Percent) {
            height = svgtypes::Length::new_(
                (height.number / 100.0) * static_cast<double>(opt.default_size.height()),
                svgtypes::LengthUnit::None);
        }
        restore_viewbox = true;
    }

    std::optional<tiny_skia_path::Size> size;
    if (view_box) {
        state.view_box = NonZeroRect::from_xywh(
            static_cast<float>(view_box->x), static_cast<float>(view_box->y),
            static_cast<float>(view_box->w), static_cast<float>(view_box->h)).value();

        float w;
        float h;
        if (width.unit == svgtypes::LengthUnit::Percent) {
            w = state.view_box.width() * static_cast<float>(width.number / 100.0);
        } else {
            w = units::convert_user_length(width, svg, svgtree::AId::Width, state);
        }
        if (height.unit == svgtypes::LengthUnit::Percent) {
            h = state.view_box.height() * static_cast<float>(height.number / 100.0);
        } else {
            h = units::convert_user_length(height, svg, svgtree::AId::Height, state);
        }

        // If exactly one of width and height is specified, compute the missing
        // dimension from the specified one and the viewBox aspect ratio.
        bool has_w = svg.has_attribute(svgtree::AId::Width);
        bool has_h = svg.has_attribute(svgtree::AId::Height);
        if (has_w && !has_h) {
            size = tiny_skia_path::Size::from_wh(w, state.view_box.height() * w / state.view_box.width());
        } else if (!has_w && has_h) {
            size = tiny_skia_path::Size::from_wh(state.view_box.width() * h / state.view_box.height(), h);
        } else {
            size = tiny_skia_path::Size::from_wh(w, h);
        }
    } else {
        size = tiny_skia_path::Size::from_wh(
            units::convert_user_length(width, svg, svgtree::AId::Width, state),
            units::convert_user_length(height, svg, svgtree::AId::Height, state));
    }

    if (!size) return std::nullopt; // Error::InvalidSize
    return size;
}

} // namespace usvg::parser::converter

#include "parser/units.hpp"
#include "parser/shapes.hpp"
#include "parser/style.hpp"
#include "parser/paint_server.hpp"

namespace usvg::parser::converter {

// Port of converter.rs Cache::gen_*_id: loop until the generated id is unique.
static NonEmptyString gen_id(Cache& cache, const char* prefix, size_t& index) {
    for (;;) {
        ++index;
        std::string new_id = std::string(prefix) + std::to_string(index);
        if (cache.svg_doc && cache.svg_doc->element_by_id(new_id).is_null()) {
            return *NonEmptyString::new_(std::move(new_id));
        }
    }
}

NonEmptyString Cache::gen_linear_gradient_id() { return gen_id(*this, "linearGradient", linear_gradient_index); }
NonEmptyString Cache::gen_radial_gradient_id() { return gen_id(*this, "radialGradient", radial_gradient_index); }
Cache::Cache()
    : fonts(std::make_shared<usvg::text::FontCache>(std::make_shared<fontdb::Database>())) {}

// Port of `Cache::new(svg_doc, fontdb)`.
Cache Cache::new_(const svgtree::Document* svg_doc, std::shared_ptr<fontdb::Database> fontdb) {
    Cache c;
    c.fonts = std::make_shared<usvg::text::FontCache>(std::move(fontdb));
    c.svg_doc = svg_doc;
    return c;
}

NonEmptyString Cache::gen_pattern_id() { return gen_id(*this, "pattern", pattern_index); }
NonEmptyString Cache::gen_clip_path_id() { return gen_id(*this, "clipPath", clip_path_index); }
NonEmptyString Cache::gen_text_path_id() { return gen_id(*this, "textPathPath", text_path_index); }
NonEmptyString Cache::gen_mask_id() { return gen_id(*this, "mask", mask_index); }
NonEmptyString Cache::gen_filter_id() { return gen_id(*this, "filter", filter_index); }
NonEmptyString Cache::gen_image_id() { return gen_id(*this, "image", image_index); }

// Port of converter.rs background_path.
static std::shared_ptr<Path> background_path(const svgtypes::Color& background_color,
                                             const std::optional<Rect>& area) {
    if (!area) return nullptr;

    auto opacity = tiny_skia_path::NormalizedF32::new_clamped(
        static_cast<float>(background_color.alpha) / 255.0f);

    tiny_skia_path::PathBuilder builder;
    builder.push_rect(*area);
    auto tp = builder.finish();
    if (!tp) return nullptr;

    auto fill = std::make_optional<Fill>();
    fill->paint.kind = Paint::Kind::Color;
    fill->paint.color = Color::new_rgb(background_color.red, background_color.green, background_color.blue);
    fill->opacity = usvg::Opacity{opacity.get()};

    auto path = std::make_shared<Path>(Path::new_simple(std::make_shared<tiny_skia_path::Path>(std::move(*tp))));
    path->fill = fill;

    return path;
}

// Port of converter.rs calculate_svg_bbox: when the SVG size came from the
// percentage fallback (no viewBox), derive the real size from the content bbox.
static void calculate_svg_bbox(Tree& tree) {
    auto bbox = tree.root->abs_bounding_box();
    if (!bbox) return;
    auto size = tiny_skia_path::Size::from_wh(bbox->right(), bbox->bottom());
    if (size) {
        tree.size = *size;
    }
}

std::optional<Tree> convert_doc(const svgtree::Document& doc, const Options& opt,
                                ErrorKind* error_kind) {
    if (error_kind) *error_kind = ErrorKind::ParsingFailed;
    Tree tree;
    tree.root = std::make_shared<Group>();

    auto svg = doc.root_element();
    if (svg.is_null()) return std::nullopt;

    State state;
    state.opt = &opt;
    state.view_box = NonZeroRect::from_xywh(0.0f, 0.0f, 100.0f, 100.0f).value();

    bool restore_viewbox = false;
    auto size = resolve_svg_size(svg, opt, state, restore_viewbox);
    if (!size) {
        // Error::InvalidSize (converter.rs line 489).
        if (error_kind) *error_kind = ErrorKind::InvalidSize;
        return std::nullopt;
    }
    tree.size = *size;

    // Port of converter.rs: view_box = ViewBox { rect: svg.parse_viewbox().unwrap_or(size...), aspect }.
    ViewBox view_box;
    {
        std::optional<NonZeroRect> vb;
        if (auto a = svg.attribute(svgtree::AId::ViewBox)) {
            auto parsed = svgtypes::viewbox_from_str(*a);
            if (auto v = std::get_if<svgtypes::ViewBox>(&parsed)) {
                vb = NonZeroRect::from_xywh(static_cast<float>(v->x), static_cast<float>(v->y),
                                            static_cast<float>(v->w), static_cast<float>(v->h));
            }
        }
        if (!vb) vb = size->to_non_zero_rect(0.0f, 0.0f);
        if (!vb) {
            if (error_kind) *error_kind = ErrorKind::InvalidSize;
            return std::nullopt;
        }
        view_box.rect = *vb;
        if (auto pa = svg.attribute(svgtree::AId::PreserveAspectRatio)) {
            auto ar = svgtypes::aspect_ratio_from_str(*pa);
            if (ar.is_ok()) view_box.aspect = ar.unwrap();
        }
    }
    state.view_box = view_box.rect;

    // background_color: only a plain color paint is used.
    std::optional<svgtypes::Color> background_color;
    if (auto a = svg.attribute(svgtree::AId::BackgroundColor)) {
        auto paint = svgtypes::paint_from_str(*a);
        if (paint.is_ok() && paint.unwrap().kind == svgtypes::PaintKind::Color) {
            background_color = paint.unwrap().color;
        }
    }

    if (!is_visible_element(svg, opt)) {
        return tree;
    }

    Cache cache = Cache::new_(&doc, opt.fontdb);

    // The root transform wraps the viewBox mapping, so its origin is resolved
    // against the viewport rather than the viewBox.
    State root_state = state;
    root_state.view_box = NonZeroRect::from_xywh(0.0f, 0.0f, size->width(), size->height()).value();
    Transform svg_ts = resolve_transform(svg, svgtree::AId::Transform, root_state);
    Transform root_ts = svg_ts.pre_concat(view_box.to_transform(tree.size));

    if (root_ts.is_identity() && !background_color) {
        // Port of converter.rs convert_doc: Rust iterates the *document root*,
        // not the `svg` element, so the root `svg` itself goes through
        // `convert_element` -> `convert_group` and its `clip-path`, `mask`,
        // `opacity`, `filter`, `mix-blend-mode` and `isolation` are applied.
        convert_children(doc.root(), state, cache, *tree.root);
    } else {
        auto g = std::make_shared<Group>();

        if (background_color) {
            if (auto path = background_path(*background_color, view_box.rect.to_rect())) {
                g->children.push_back(Node{path});
            }
        }

        g->transform = root_ts;
        g->abs_transform = root_ts;
        convert_children(doc.root(), state, cache, *g);
        tree.root->children.push_back(Node{g});
    }

    // Clear cache to make sure that all shared_ptr objects have a single strong reference.
    cache.clip_paths.clear();
    cache.masks.clear();
    cache.filters.clear();
    cache.paint.clear();

    usvg::parser::paint_server::update_paint_servers(*tree.root, Transform::identity(),
                                                     std::nullopt, std::nullopt, cache);
    tree.collect_paint_servers();
    tree.root->collect_clip_paths(tree.clip_paths);
    tree.root->collect_masks(tree.masks);
    tree.root->collect_filters(tree.filters);

    if (restore_viewbox) {
        // Port of converter.rs calculate_svg_bbox: when the size came from
        // percentage fallbacks (no viewBox), derive the real size from the
        // rendered content bbox.
        calculate_svg_bbox(tree);
    }
    return tree;
}

} // namespace usvg::parser::converter
