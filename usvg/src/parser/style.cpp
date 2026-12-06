// Port of resvg/crates/usvg/src/parser/style.rs

#include "parser/style.hpp"

#include <cmath>

#include "parser/paint_server.hpp"
#include "parser/shapes.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/paint.hpp"
#include "svgtypes/src/number.hpp"
#include "svgtypes/src/stream.hpp"
#include "tiny-skia-path/src/floating_point.hpp"

namespace usvg::parser::style {

// Port of converter.rs SvgNode::resolve_valid_length.
std::optional<tiny_skia_path::NonZeroPositiveF32> resolve_valid_length(
    const svgtree::Node& node, svgtree::AId aid, const converter::State& state, float def);

namespace {

// Port of converter.rs SvgColorExt::split_alpha.
std::pair<usvg::Color, usvg::Opacity> split_alpha(const svgtypes::Color& c) {
    return {usvg::Color::new_rgb(c.red, c.green, c.blue),
            usvg::Opacity{tiny_skia_path::NormalizedF32::new_u8(c.alpha).get()}};
}

// FromValue for Opacity: percent -> /100, unitless -> clamp; other units fail.
std::optional<usvg::Opacity> parse_opacity_value(std::string_view value) {
    auto l = svgtypes::length_from_str(value);
    if (!l.is_ok()) return std::nullopt;
    const svgtypes::Length& length = l.unwrap();
    if (length.unit == svgtypes::LengthUnit::Percent) {
        return usvg::Opacity{tiny_skia_path::NormalizedF32::new_clamped(
            static_cast<float>(length.number) / 100.0f).get()};
    }
    if (length.unit == svgtypes::LengthUnit::None) {
        return usvg::Opacity{tiny_skia_path::NormalizedF32::new_clamped(
            static_cast<float>(length.number)).get()};
    }
    return std::nullopt;
}

} // namespace

// Port of converter.rs SvgNode::resolve_length (ancestors walk).
// Exposed (C++ deviation: a free function here, an SvgNode method in Rust) because
// marker.cpp needs it too.
float resolve_length(const svgtree::Node& node, svgtree::AId aid, const converter::State& state,
                     float def) {
    for (const svgtree::Node& n : node.ancestors()) {
        if (n.has_attribute(aid)) {
            if (auto v = n.attribute(aid)) {
                auto length = svgtypes::length_from_str(*v);
                if (length.is_ok()) {
                    return units::convert_user_length(length.unwrap(), n, aid, state);
                }
                break; // invalid attribute: Rust `attribute()` returns None -> keep def
            }
        }
    }
    return def;
}

// Port of converter.rs SvgNode::resolve_valid_length.
std::optional<tiny_skia_path::NonZeroPositiveF32> resolve_valid_length(
    const svgtree::Node& node, svgtree::AId aid, const converter::State& state, float def) {
    float n = resolve_length(node, aid, state, def);
    return tiny_skia_path::NonZeroPositiveF32::new_(n);
}

// Port of style.rs from_fallback.
std::optional<usvg::Paint> from_fallback(const svgtree::Node& node,
                                         const std::optional<svgtypes::PaintFallback>& fallback,
                                         usvg::Opacity& opacity) {
    if (!fallback) return std::nullopt;

    switch (fallback->kind) {
        case svgtypes::PaintFallbackKind::None: return std::nullopt;
        case svgtypes::PaintFallbackKind::CurrentColor:
        case svgtypes::PaintFallbackKind::Color: {
            svgtypes::Color svg_color;
            if (fallback->kind == svgtypes::PaintFallbackKind::CurrentColor) {
                if (auto c = node.find_attribute(svgtree::AId::Color)) {
                    auto parsed = svgtypes::color_from_str(*c);
                    if (parsed.is_ok()) svg_color = parsed.unwrap();
                }
            } else {
                svg_color = fallback->color;
            }
            auto [color, alpha] = split_alpha(svg_color);
            opacity = alpha;
            usvg::Paint p;
            p.kind = usvg::Paint::Kind::Color;
            p.color = color;
            return p;
        }
    }
    return std::nullopt;
}

// Port of style.rs convert_paint.
std::optional<std::pair<usvg::Paint, std::optional<usvg::ContextElement>>> convert_paint(
    const svgtree::Node& node, std::string_view value, svgtree::AId aid, bool has_bbox,
    const converter::State& state, usvg::Opacity& opacity, converter::Cache& cache) {
    auto parsed = svgtypes::paint_from_str(value);
    svgtypes::Paint paint;
    if (parsed.is_ok()) {
        paint = parsed.unwrap();
    } else if (aid == svgtree::AId::Fill) {
        // warn: failed to parse fill; fallback to black
        paint = svgtypes::Paint::color_(svgtypes::Color::black());
    } else if (aid == svgtree::AId::Stroke) {
        // warn: failed to parse stroke; fallback to no stroke
        return std::nullopt;
    } else {
        return std::nullopt;
    }

    switch (paint.kind) {
        case svgtypes::PaintKind::None: return std::nullopt;
        case svgtypes::PaintKind::Inherit: return std::nullopt; // already resolved by svgtree
        case svgtypes::PaintKind::ContextFill: {
            if (state.context_element) {
                auto [f, s] = *state.context_element;
                if (f) return std::make_pair(f->paint, f->context_element);
            }
            return std::nullopt;
        }
        case svgtypes::PaintKind::ContextStroke: {
            if (state.context_element) {
                auto [f, s] = *state.context_element;
                if (s) return std::make_pair(s->paint, s->context_element);
            }
            return std::nullopt;
        }
        case svgtypes::PaintKind::CurrentColor:
        case svgtypes::PaintKind::Color: {
            svgtypes::Color svg_color = svgtypes::Color::black();
            if (paint.kind == svgtypes::PaintKind::Color) {
                svg_color = paint.color;
            } else if (auto c = node.find_attribute(svgtree::AId::Color)) {
                auto parsed_c = svgtypes::color_from_str(*c);
                if (parsed_c.is_ok()) svg_color = parsed_c.unwrap();
            }
            auto [color, alpha] = split_alpha(svg_color);
            opacity = alpha;
            usvg::Paint out;
            out.kind = usvg::Paint::Kind::Color;
            out.color = color;
            return std::make_pair(out, std::optional<usvg::ContextElement>(std::nullopt));
        }
        case svgtypes::PaintKind::FuncIRI: {
            svgtree::Node link = node.document()->element_by_id(paint.iri);
            if (!link.is_null()) {
                auto tag_name = link.tag_name();
                if (tag_name && eid_is_paint_server(*tag_name)) {
                    auto soc = paint_server::convert(link, state, cache);
                    if (soc && soc->kind == paint_server::ServerOrColor::Kind::Server) {
                        // We can use a paint server node with ObjectBoundingBox units
                        // for painting only when the shape itself has a bbox.
                        //
                        // See SVG spec 7.11 for details.
                        if (!has_bbox && paint_server::paint_units(soc->server) == usvg::Units::ObjectBoundingBox) {
                            auto p = from_fallback(node, paint.fallback, opacity);
                            if (!p) return std::nullopt;
                            return std::make_pair(*p, std::optional<usvg::ContextElement>(std::nullopt));
                        }
                        return std::make_pair(soc->server, std::optional<usvg::ContextElement>(std::nullopt));
                    }
                    if (soc && soc->kind == paint_server::ServerOrColor::Kind::Color) {
                        opacity = soc->opacity;
                        usvg::Paint out;
                        out.kind = usvg::Paint::Kind::Color;
                        out.color = soc->color;
                        return std::make_pair(out, std::optional<usvg::ContextElement>(std::nullopt));
                    }
                    auto p = from_fallback(node, paint.fallback, opacity);
                    if (!p) return std::nullopt;
                    return std::make_pair(*p, std::optional<usvg::ContextElement>(std::nullopt));
                }
                // warn: cannot be used to paint a shape
                return std::nullopt;
            }
            auto p = from_fallback(node, paint.fallback, opacity);
            if (!p) return std::nullopt;
            return std::make_pair(*p, std::optional<usvg::ContextElement>(std::nullopt));
        }
    }
    return std::nullopt;
}

std::optional<usvg::Fill> resolve_fill(const svgtree::Node& node, bool has_bbox,
                                       const converter::State& state, converter::Cache& cache) {
    if (state.parent_clip_path) {
        // A `clipPath` child can be filled only with a black color.
        usvg::Fill f;
        f.paint.kind = usvg::Paint::Kind::Color;
        f.paint.color = usvg::Color::black();
        f.opacity = usvg::Opacity::one();
        auto rule = node.find_attribute(svgtree::AId::ClipRule);
        if (rule && *rule == "evenodd") f.rule = usvg::FillRule::EvenOdd;
        f.context_element = std::nullopt;
        return f;
    }

    usvg::Opacity sub_opacity = usvg::Opacity::one();
    usvg::Paint paint;
    std::optional<usvg::ContextElement> context_element;

    bool ancestor_has_fill = false;
    for (const svgtree::Node& n : node.ancestors()) {
        if (n.has_attribute(svgtree::AId::Fill)) { ancestor_has_fill = true; break; }
    }
    if (ancestor_has_fill) {
        auto value = node.find_attribute(svgtree::AId::Fill);
        if (!value) return std::nullopt;
        auto res = convert_paint(node, *value, svgtree::AId::Fill, has_bbox, state, sub_opacity, cache);
        if (!res) return std::nullopt;
        paint = res->first;
        context_element = res->second;
    } else {
        // Default fill is black.
        paint.kind = usvg::Paint::Kind::Color;
        paint.color = usvg::Color::black();
    }

    usvg::Opacity fill_opacity = usvg::Opacity::one();
    if (auto fo = node.find_attribute(svgtree::AId::FillOpacity)) {
        if (auto o = parse_opacity_value(*fo)) fill_opacity = *o;
    }

    usvg::Fill f;
    f.paint = paint;
    f.opacity = usvg::Opacity{sub_opacity.get() * fill_opacity.get()};
    f.rule = usvg::FillRule::NonZero;
    auto rule = node.find_attribute(svgtree::AId::FillRule);
    if (rule && *rule == "evenodd") f.rule = usvg::FillRule::EvenOdd;
    f.context_element = context_element;
    return f;
}

std::optional<usvg::Stroke> resolve_stroke(const svgtree::Node& node, bool has_bbox,
                                           const converter::State& state, converter::Cache& cache) {
    if (state.parent_clip_path) {
        // A `clipPath` child cannot be stroked.
        return std::nullopt;
    }

    auto value = node.find_attribute(svgtree::AId::Stroke);
    if (!value) return std::nullopt;

    usvg::Opacity sub_opacity = usvg::Opacity::one();
    auto res = convert_paint(node, *value, svgtree::AId::Stroke, has_bbox, state, sub_opacity, cache);
    if (!res) return std::nullopt;
    auto [paint, context_element] = *res;

    auto width = resolve_valid_length(node, svgtree::AId::StrokeWidth, state, 1.0f);
    if (!width) return std::nullopt;

    // Must be bigger than 1.
    float miterlimit = 4.0f;
    if (auto ml = node.find_attribute(svgtree::AId::StrokeMiterlimit)) {
        // Port of svgtypes::Number::from_str: the whole value must be a number,
        // so `5mm` / `20%` are rejected and the 4.0 default is kept.
        auto mv = svgtypes::Number::from_str(*ml);
        if (mv.is_ok()) miterlimit = static_cast<float>(mv.unwrap().value);
    }
    if (miterlimit < 1.0f) miterlimit = 1.0f;

    usvg::Opacity stroke_opacity = usvg::Opacity::one();
    if (auto so = node.find_attribute(svgtree::AId::StrokeOpacity)) {
        if (auto o = parse_opacity_value(*so)) stroke_opacity = *o;
    }

    usvg::Stroke s;
    s.paint = paint;
    s.dasharray = conv_dasharray(node, state);
    s.dashoffset = resolve_length(node, svgtree::AId::StrokeDashoffset, state, 0.0f);
    s.miterlimit = usvg::StrokeMiterlimit::new_(miterlimit);
    s.opacity = usvg::Opacity{sub_opacity.get() * stroke_opacity.get()};
    s.width = usvg::StrokeWidth{width->get()};
    s.linecap = usvg::LineCap::Butt;
    if (auto lc = node.find_attribute(svgtree::AId::StrokeLinecap)) {
        if (*lc == "round") s.linecap = usvg::LineCap::Round;
        else if (*lc == "square") s.linecap = usvg::LineCap::Square;
    }
    s.linejoin = usvg::LineJoin::Miter;
    if (auto lj = node.find_attribute(svgtree::AId::StrokeLinejoin)) {
        if (*lj == "miter-clip") s.linejoin = usvg::LineJoin::MiterClip;
        else if (*lj == "round") s.linejoin = usvg::LineJoin::Round;
        else if (*lj == "bevel") s.linejoin = usvg::LineJoin::Bevel;
    }
    s.context_element = context_element;

    return s;
}

void calibrate_path_dashes(const svgtree::Node& node, const tiny_skia_path::Path& path,
                           usvg::Stroke& stroke) {
    if (!stroke.dasharray) return;
    auto author_length = shapes::author_path_length(node);
    if (!author_length) return;

    double length = shapes::path_length(path);

    if (*author_length == 0.0f) {
        // Every non-zero dash and gap becomes infinite, so the first one decides whether
        // the rest of each subpath is painted. A gap longer than the whole path stands in
        // for an infinite one. The offset becomes infinite as well, which leaves the dash
        // pattern undefined, so it is ignored.
        stroke.dashoffset = 0.0f;
        std::optional<size_t> pos;
        for (size_t i = 0; i < stroke.dasharray->size(); ++i) {
            if ((*stroke.dasharray)[i] > 0.0f) { pos = i; break; }
        }
        if (pos && *pos % 2 == 1) {
            *stroke.dasharray = {0.0f, static_cast<float>(length + 1.0)};
        } else {
            stroke.dasharray = std::nullopt;
        }
        return;
    }

    float scale = static_cast<float>(length / static_cast<double>(*author_length));
    for (float& dash : *stroke.dasharray) {
        dash = static_cast<float>(static_cast<double>(dash) * static_cast<double>(scale));
    }
    stroke.dashoffset = static_cast<float>(static_cast<double>(stroke.dashoffset) * static_cast<double>(scale));
}

// Prepare the 'stroke-dasharray' according to:
// https://www.w3.org/TR/SVG11/painting.html#StrokeDasharrayProperty
std::optional<std::vector<float>> conv_dasharray(const svgtree::Node& node,
                                                 const converter::State& state) {
    // Find the closest ancestor (including self) with stroke-dasharray.
    svgtree::Node found;
    for (const svgtree::Node& a : node.ancestors()) {
        if (a.has_attribute(svgtree::AId::StrokeDasharray)) { found = a; break; }
    }
    if (found.is_null()) return std::nullopt;

    auto list = units::convert_list(found, svgtree::AId::StrokeDasharray, state);
    if (!list) return std::nullopt;

    // `A negative value is an error`
    for (float n : *list) {
        if (std::signbit(n)) return std::nullopt;
    }

    // `If the sum of the values is zero, then the stroke is rendered
    // as if a value of none were specified.`
    {
        float sum = 0.0f;
        for (float n : *list) sum += n;
        if (approx_zero_ulps(sum, 4)) return std::nullopt;
    }

    // `If an odd number of values is provided, then the list of values
    // is repeated to yield an even number of values.`
    if (list->size() % 2 != 0) {
        std::vector<float> tmp_list = *list;
        tmp_list.insert(tmp_list.end(), list->begin(), list->end());
        return tmp_list;
    }

    return list;
}

} // namespace usvg::parser::style
