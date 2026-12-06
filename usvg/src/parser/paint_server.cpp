// Port of resvg/crates/usvg/src/parser/paint_server.rs

#include "parser/paint_server.hpp"

#include <cmath>

#include "parser/units.hpp"
#include "text/layout.hpp"
#include "svgtypes/src/aspect_ratio.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/paint.hpp"
#include "svgtypes/src/transform.hpp"
#include "svgtypes/src/viewbox.hpp"
#include "tiny-skia-path/src/floating_point.hpp"
#include "tiny-skia-path/src/rect.hpp"
#include "tiny-skia-path/src/scalar.hpp"

namespace usvg::parser::paint_server {

namespace {

// Port of svgtree FromValue for Units.
std::optional<usvg::Units> parse_units_value(std::string_view value) {
    if (value == "userSpaceOnUse") return usvg::Units::UserSpaceOnUse;
    if (value == "objectBoundingBox") return usvg::Units::ObjectBoundingBox;
    return std::nullopt;
}

// Port of svgtree FromValue for SpreadMethod.
std::optional<usvg::SpreadMethod> parse_spread_method_value(std::string_view value) {
    if (value == "pad") return usvg::SpreadMethod::Pad;
    if (value == "reflect") return usvg::SpreadMethod::Reflect;
    if (value == "repeat") return usvg::SpreadMethod::Repeat;
    return std::nullopt;
}

// FromValue for Transform: invalid transform falls back to identity.
std::optional<usvg::Transform> parse_transform_value(std::string_view value) {
    auto ts = svgtypes::transform_from_str(value);
    if (!ts.is_ok()) return std::nullopt;
    const auto& t = ts.unwrap();
    usvg::Transform out = usvg::Transform::from_row(
        static_cast<float>(t.a), static_cast<float>(t.b), static_cast<float>(t.c),
        static_cast<float>(t.d), static_cast<float>(t.e), static_cast<float>(t.f));
    if (!std::isfinite(out.sx) || !std::isfinite(out.kx) || !std::isfinite(out.ky) ||
        !std::isfinite(out.sy) || !std::isfinite(out.tx) || !std::isfinite(out.ty)) {
        return usvg::Transform::identity();
    }
    return out;
}

bool is_valid_transform_value(std::string_view value) {
    auto ts = svgtypes::transform_from_str(value);
    if (!ts.is_ok()) return false;
    const auto& t = ts.unwrap();
    return std::isfinite(t.a) && std::isfinite(t.b) && std::isfinite(t.c) &&
           std::isfinite(t.d) && std::isfinite(t.e) && std::isfinite(t.f);
}

// Port of converter.rs SvgNode::parse_viewbox.
std::optional<tiny_skia_path::NonZeroRect> parse_viewbox(const svgtree::Node& node) {
    auto a = node.attribute(svgtree::AId::ViewBox);
    if (!a) return std::nullopt;
    auto parsed = svgtypes::viewbox_from_str(*a);
    if (auto v = std::get_if<svgtypes::ViewBox>(&parsed)) {
        return tiny_skia_path::NonZeroRect::from_xywh(
            static_cast<float>(v->x), static_cast<float>(v->y),
            static_cast<float>(v->w), static_cast<float>(v->h));
    }
    return std::nullopt;
}

// Port of paint_server.rs resolve_attr: an attribute with an invalid value counts
// as not specified, so it is resolved from the template instead.
svgtree::Node resolve_attr(const svgtree::Node& node, svgtree::AId name,
                           bool (*try_parse)(std::string_view)) {
    if (auto a = node.attribute(name)) {
        if (try_parse(*a)) return node;
    }

    switch (node.tag_name().value_or(svgtree::EId::Svg)) {
        case svgtree::EId::Pattern: {
            // Port of resolve_pattern_attr: attributes can be resolved from any
            // `<pattern>` referenced via `xlink:href`.
            for (const svgtree::Node& link : node.href_iter()) {
                auto tag_name = link.tag_name();
                if (!tag_name) return node;
                if (*tag_name != svgtree::EId::Pattern) break;

                if (auto a = link.attribute(name)) {
                    if (try_parse(*a)) return link;
                }
            }
            break;
        }
        case svgtree::EId::Filter: {
            // Port of resolve_filter_attr: attributes can be resolved from any
            // `<filter>` referenced via `xlink:href`.
            for (const svgtree::Node& link : node.href_iter()) {
                auto tag_name = link.tag_name();
                if (!tag_name) return node;
                if (*tag_name != svgtree::EId::Filter) break;

                if (auto a = link.attribute(name)) {
                    if (try_parse(*a)) return link;
                }
            }
            break;
        }
        case svgtree::EId::LinearGradient:
        case svgtree::EId::RadialGradient: {
            // resolve_lg_attr / resolve_rg_attr share the "any gradient" branch.
            for (const svgtree::Node& link : node.href_iter()) {
                auto tag_name = link.tag_name();
                if (!tag_name) return node;

                // Coordinates can be resolved only from a ref element with the same type.
                bool coord_pair;
                switch (name) {
                    case svgtree::AId::X1: case svgtree::AId::Y1:
                    case svgtree::AId::X2: case svgtree::AId::Y2:
                        coord_pair = *tag_name == svgtree::EId::LinearGradient;
                        break;
                    case svgtree::AId::Cx: case svgtree::AId::Cy:
                    case svgtree::AId::R: case svgtree::AId::Fr:
                    case svgtree::AId::Fx: case svgtree::AId::Fy:
                        coord_pair = *tag_name == svgtree::EId::RadialGradient;
                        break;
                    // Other attributes can be resolved from any kind of gradient.
                    case svgtree::AId::GradientUnits:
                    case svgtree::AId::SpreadMethod:
                    case svgtree::AId::GradientTransform:
                        coord_pair = *tag_name == svgtree::EId::LinearGradient ||
                                     *tag_name == svgtree::EId::RadialGradient;
                        break;
                    default:
                        coord_pair = false;
                        break;
                }
                if (!coord_pair) break;

                if (auto a = link.attribute(name)) {
                    if (try_parse(*a)) return link;
                }
            }
            break;
        }
        default:
            break;
    }

    return node;
}

} // namespace

usvg::ColorInterpolation convert_color_interpolation(const svgtree::Node& node) {
    auto v = node.find_attribute(svgtree::AId::ColorInterpolation);
    if (v && *v == "linearRGB") return usvg::ColorInterpolation::LinearRGB;
    return usvg::ColorInterpolation::SRGB;
}

usvg::Units convert_units(const svgtree::Node& node, svgtree::AId name, usvg::Units def) {
    svgtree::Node n = resolve_attr(node, name, [](std::string_view v) {
        return parse_units_value(v).has_value();
    });
    if (auto a = n.attribute(name)) {
        if (auto u = parse_units_value(*a)) return *u;
    }
    return def;
}

// Port of paint_server.rs resolve_number.
float resolve_number(const svgtree::Node& node, svgtree::AId name, usvg::Units units,
                     const converter::State& state, svgtypes::Length def) {
    svgtree::Node n = resolve_attr(node, name, [](std::string_view v) {
        return svgtypes::length_from_str(v).is_ok();
    });
    svgtypes::Length length = def;
    if (auto a = n.attribute(name)) {
        auto l = svgtypes::length_from_str(*a);
        if (l.is_ok()) length = l.unwrap();
    }
    return units::convert_length(length, n, name, units, state);
}

// Port of paint_server.rs convert_spread_method.
static usvg::SpreadMethod convert_spread_method(const svgtree::Node& node) {
    svgtree::Node n = resolve_attr(node, svgtree::AId::SpreadMethod, [](std::string_view v) {
        return parse_spread_method_value(v).has_value();
    });
    if (auto a = n.attribute(svgtree::AId::SpreadMethod)) {
        if (auto m = parse_spread_method_value(*a)) return *m;
    }
    return usvg::SpreadMethod::Pad; // Default
}

// Port of paint_server.rs find_gradient_with_stops.
static svgtree::Node find_gradient_with_stops(const svgtree::Node& node) {
    for (const svgtree::Node& link : node.href_iter()) {
        auto tag_name = link.tag_name();
        if (!tag_name || !eid_is_gradient(*tag_name)) {
            return svgtree::Node(); // warn: cannot reference non-gradient
        }

        bool has_stop = false;
        for (const svgtree::Node& n : link.children()) {
            if (n.has_tag_name(svgtree::EId::Stop)) { has_stop = true; break; }
        }
        if (has_stop) return link;
    }
    return svgtree::Node();
}

// Port of paint_server.rs convert_stops.
static std::vector<usvg::Stop> convert_stops(const svgtree::Node& grad) {
    std::vector<usvg::Stop> stops;

    svgtypes::Length prev_offset = svgtypes::Length::zero();
    for (const svgtree::Node& stop : grad.children()) {
        if (!stop.has_tag_name(svgtree::EId::Stop)) {
            continue; // warn: invalid gradient child
        }

        // `number` can be either a number or a percentage.
        svgtypes::Length offset = prev_offset;
        if (auto a = stop.attribute(svgtree::AId::Offset)) {
            auto l = svgtypes::length_from_str(*a);
            if (l.is_ok()) offset = l.unwrap();
        }
        double offset_number;
        switch (offset.unit) {
            case svgtypes::LengthUnit::None: offset_number = offset.number; break;
            case svgtypes::LengthUnit::Percent: offset_number = offset.number / 100.0; break;
            default: offset_number = prev_offset.number; break;
        }
        prev_offset = svgtypes::Length::new_number(offset_number);
        float offset_clamped = tiny_skia_path::scalar::bound(static_cast<float>(offset_number), 0.0f, 1.0f);

        // stop-color: FromValue for svgtypes::Color (currentColor resolves to inherited Color).
        svgtypes::Color svg_color = svgtypes::Color::black();
        if (auto sc = stop.find_attribute(svgtree::AId::StopColor)) {
            if (*sc == "currentColor") {
                auto color_attr = stop.find_attribute(svgtree::AId::Color);
                if (color_attr) {
                    auto c = svgtypes::color_from_str(*color_attr);
                    if (c.is_ok()) svg_color = c.unwrap();
                }
            } else {
                auto c = svgtypes::color_from_str(*sc);
                if (c.is_ok()) svg_color = c.unwrap();
            }
        }

        usvg::Color color = usvg::Color::new_rgb(svg_color.red, svg_color.green, svg_color.blue);
        usvg::Opacity alpha = usvg::Opacity{tiny_skia_path::NormalizedF32::new_u8(svg_color.alpha).get()};

        usvg::Opacity stop_opacity = usvg::Opacity::one();
        if (auto so = stop.find_attribute(svgtree::AId::StopOpacity)) {
            auto l = svgtypes::length_from_str(*so);
            if (l.is_ok()) {
                const svgtypes::Length& length = l.unwrap();
                if (length.unit == svgtypes::LengthUnit::Percent) {
                    stop_opacity.value = tiny_skia_path::NormalizedF32::new_clamped(
                        static_cast<float>(length.number) / 100.0f).get();
                } else if (length.unit == svgtypes::LengthUnit::None) {
                    stop_opacity.value = tiny_skia_path::NormalizedF32::new_clamped(
                        static_cast<float>(length.number)).get();
                }
            }
        }

        usvg::Stop s;
        s.offset.value = tiny_skia_path::NormalizedF32::new_clamped(offset_clamped).get();
        s.color = color;
        s.opacity = usvg::Opacity{alpha.get() * stop_opacity.get()};
        stops.push_back(s);
    }

    // Remove stops with equal offset.
    //
    // Example:
    // offset="0.5"
    // offset="0.7"
    // offset="0.7" <-- this one should be removed
    // offset="0.7"
    // offset="0.9"
    if (stops.size() >= 3) {
        size_t i = 0;
        while (i < stops.size() - 2) {
            float offset1 = stops[i + 0].offset.get();
            float offset2 = stops[i + 1].offset.get();
            float offset3 = stops[i + 2].offset.get();

            if (approx_zero_ulps(offset1 - offset2, 4) && approx_zero_ulps(offset2 - offset3, 4)) {
                // Remove offset in the middle.
                stops.erase(stops.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            } else {
                i += 1;
            }
        }
    }

    // Remove zeros.
    if (stops.size() >= 2) {
        size_t i = 0;
        while (i < stops.size() - 1) {
            float offset1 = stops[i + 0].offset.get();
            float offset2 = stops[i + 1].offset.get();

            if (approx_zero_ulps(offset1, 4) && approx_zero_ulps(offset2, 4)) {
                stops[i + 1].offset.value =
                    tiny_skia_path::NormalizedF32::new_clamped(offset1 + 1.1920929e-7f).get();
            }

            i += 1;
        }
    }

    // Shift equal offsets.
    if (stops.size() >= 2) {
        size_t i = 1;
        while (i < stops.size()) {
            float offset1 = stops[i - 1].offset.get();
            float offset2 = stops[i - 0].offset.get();

            // Next offset must be smaller then previous.
            if (offset1 > offset2 || approx_zero_ulps(offset1 - offset2, 4)) {
                // Make previous offset a bit smaller.
                float new_offset = offset1 - 1.1920929e-7f;
                stops[i - 1].offset.value = tiny_skia_path::NormalizedF32::new_clamped(new_offset).get();
                stops[i - 0].offset.value = tiny_skia_path::NormalizedF32::new_clamped(offset1).get();
            }

            i += 1;
        }
    }

    return stops;
}

// Port of paint_server.rs stops_to_color.
static std::optional<ServerOrColor> stops_to_color(const std::vector<usvg::Stop>& stops) {
    if (stops.empty()) return std::nullopt;
    ServerOrColor out;
    out.kind = ServerOrColor::Kind::Color;
    out.color = stops[0].color;
    out.opacity = stops[0].opacity;
    return out;
}

// Port of paint_server.rs convert_linear.
static std::optional<ServerOrColor> convert_linear(const svgtree::Node& node,
                                                   const converter::State& state) {
    auto id = NonEmptyString::new_(std::string(node.element_id()));
    if (!id) return std::nullopt;

    svgtree::Node grad = find_gradient_with_stops(node);
    if (grad.is_null()) return std::nullopt;
    std::vector<usvg::Stop> stops = convert_stops(grad);
    if (stops.size() < 2) return stops_to_color(stops);

    usvg::Units units = convert_units(node, svgtree::AId::GradientUnits, usvg::Units::ObjectBoundingBox);

    // resolve_attr::<Transform>(node, AId::GradientTransform)
    //   .resolve_transform(AId::GradientTransform, state)
    // Rust resolves transform-origin as well (even on gradients/patterns), and
    // an invalid transform value yields the identity matrix, so call the shared
    // helper instead of re-implementing the parse here.
    usvg::Transform transform = converter::resolve_transform(
        resolve_attr(node, svgtree::AId::GradientTransform, is_valid_transform_value),
        svgtree::AId::GradientTransform, state);

    usvg::LinearGradient gradient;
    gradient.x1 = resolve_number(node, svgtree::AId::X1, units, state, svgtypes::Length::zero());
    gradient.y1 = resolve_number(node, svgtree::AId::Y1, units, state, svgtypes::Length::zero());
    gradient.x2 = resolve_number(node, svgtree::AId::X2, units, state,
                                 svgtypes::Length::new_(100.0, svgtypes::LengthUnit::Percent));
    gradient.y2 = resolve_number(node, svgtree::AId::Y2, units, state, svgtypes::Length::zero());
    gradient.base.id = *id;
    gradient.base.units = units;
    gradient.base.transform = transform;
    gradient.base.spread_method = convert_spread_method(node);
    gradient.base.color_interpolation = convert_color_interpolation(node);
    gradient.base.stops = std::move(stops);

    ServerOrColor out;
    out.kind = ServerOrColor::Kind::Server;
    out.server.kind = usvg::Paint::Kind::LinearGradient;
    out.server.linear_gradient = std::make_shared<usvg::LinearGradient>(std::move(gradient));
    return out;
}

// Port of paint_server.rs convert_radial.
static std::optional<ServerOrColor> convert_radial(const svgtree::Node& node,
                                                   const converter::State& state) {
    auto id = NonEmptyString::new_(std::string(node.element_id()));
    if (!id) return std::nullopt;

    svgtree::Node grad = find_gradient_with_stops(node);
    if (grad.is_null()) return std::nullopt;
    std::vector<usvg::Stop> stops = convert_stops(grad);
    if (stops.size() < 2) return stops_to_color(stops);

    usvg::Units units = convert_units(node, svgtree::AId::GradientUnits, usvg::Units::ObjectBoundingBox);
    float r = resolve_number(node, svgtree::AId::R, units, state,
                             svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent));
    float fr = resolve_number(node, svgtree::AId::Fr, units, state, svgtypes::Length::zero());

    // 'A value of zero will cause the area to be painted as a single color
    // using the color and opacity of the last gradient stop.'
    if (!usvg::is_valid_length_f32(r)) {
        const usvg::Stop& stop = stops.back();
        ServerOrColor out;
        out.kind = ServerOrColor::Kind::Color;
        out.color = stop.color;
        out.opacity = stop.opacity;
        return out;
    }

    usvg::SpreadMethod spread_method = convert_spread_method(node);
    float cx = resolve_number(node, svgtree::AId::Cx, units, state,
                              svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent));
    float cy = resolve_number(node, svgtree::AId::Cy, units, state,
                              svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent));
    float fx = resolve_number(node, svgtree::AId::Fx, units, state,
                              svgtypes::Length::new_number(static_cast<double>(cx)));
    float fy = resolve_number(node, svgtree::AId::Fy, units, state,
                              svgtypes::Length::new_number(static_cast<double>(cy)));
    // resolve_attr::<Transform>(node, AId::GradientTransform)
    //   .resolve_transform(AId::GradientTransform, state)
    usvg::Transform transform = converter::resolve_transform(
        resolve_attr(node, svgtree::AId::GradientTransform, is_valid_transform_value),
        svgtree::AId::GradientTransform, state);

    usvg::RadialGradient gradient;
    gradient.cx = cx;
    gradient.cy = cy;
    gradient.r = r; // PositiveF32::new(r).unwrap(): checked via is_valid_length above
    gradient.fx = fx;
    gradient.fy = fy;
    gradient.fr = fr > 0.0f && std::isfinite(fr) ? fr : 0.0f; // PositiveF32 or ZERO
    gradient.base.id = *id;
    gradient.base.units = units;
    gradient.base.transform = transform;
    gradient.base.spread_method = spread_method;
    gradient.base.color_interpolation = convert_color_interpolation(node);
    gradient.base.stops = std::move(stops);

    ServerOrColor out;
    out.kind = ServerOrColor::Kind::Server;
    out.server.kind = usvg::Paint::Kind::RadialGradient;
    out.server.radial_gradient = std::make_shared<usvg::RadialGradient>(std::move(gradient));
    return out;
}

// Port of paint_server.rs find_pattern_with_children.
static svgtree::Node find_pattern_with_children(const svgtree::Node& node) {
    for (const svgtree::Node& link : node.href_iter()) {
        auto tag_name = link.tag_name();
        if (!tag_name || *tag_name != svgtree::EId::Pattern) {
            return svgtree::Node(); // warn: cannot reference non-pattern via xlink:href
        }

        if (link.has_children()) return link;
    }
    return svgtree::Node();
}

// Port of paint_server.rs convert_pattern.
static std::optional<ServerOrColor> convert_pattern(const svgtree::Node& node,
                                                    const converter::State& state,
                                                    converter::Cache& cache) {
    svgtree::Node node_with_children = find_pattern_with_children(node);
    if (node_with_children.is_null()) return std::nullopt;

    auto id = NonEmptyString::new_(std::string(node.element_id()));
    if (!id) return std::nullopt;

    std::optional<usvg::ViewBox> view_box;
    {
        svgtree::Node n1 = resolve_attr(node, svgtree::AId::ViewBox, [](std::string_view v) {
            return svgtypes::viewbox_from_str(v).index() == 0;
        });
        svgtree::Node n2 = resolve_attr(node, svgtree::AId::PreserveAspectRatio,
                                        [](std::string_view v) {
                                            return svgtypes::aspect_ratio_from_str(v).is_ok();
                                        });
        if (auto vb = parse_viewbox(n1)) {
            usvg::ViewBox box;
            box.rect = *vb;
            if (auto a = n2.attribute(svgtree::AId::PreserveAspectRatio)) {
                auto ar = svgtypes::aspect_ratio_from_str(*a);
                if (ar.is_ok()) box.aspect = ar.unwrap();
            }
            view_box = box;
        }
    }

    usvg::Units units = convert_units(node, svgtree::AId::PatternUnits,
                                      usvg::Units::ObjectBoundingBox);
    usvg::Units content_units = convert_units(node, svgtree::AId::PatternContentUnits,
                                              usvg::Units::UserSpaceOnUse);

    // resolve_attr::<Transform>(node, AId::PatternTransform)
    //   .resolve_transform(AId::PatternTransform, state)
    usvg::Transform transform = converter::resolve_transform(
        resolve_attr(node, svgtree::AId::PatternTransform, is_valid_transform_value),
        svgtree::AId::PatternTransform, state);

    auto rect = tiny_skia_path::NonZeroRect::from_xywh(
        resolve_number(node, svgtree::AId::X, units, state, svgtypes::Length::zero()),
        resolve_number(node, svgtree::AId::Y, units, state, svgtypes::Length::zero()),
        resolve_number(node, svgtree::AId::Width, units, state, svgtypes::Length::zero()),
        resolve_number(node, svgtree::AId::Height, units, state, svgtypes::Length::zero()));
    if (!rect) return std::nullopt; // warn: pattern has an invalid size

    usvg::Pattern patt;
    patt.id = *id;
    patt.units = units;
    patt.content_units = content_units;
    patt.transform = transform;
    patt.rect = *rect;
    patt.view_box = view_box;
    patt.root = std::make_shared<usvg::Group>(usvg::Group::empty());

    // We can apply viewbox transform only for user space coordinates.
    // Otherwise we need a bounding box, which is unknown at this point.
    bool children_ok = false;
    if (patt.view_box && patt.units == usvg::Units::UserSpaceOnUse &&
        patt.content_units == usvg::Units::UserSpaceOnUse) {
        usvg::Group g = usvg::Group::empty();
        g.transform = patt.view_box->to_transform(patt.rect.size());
        g.abs_transform = g.transform;

        converter::State child_state = state; // Rust passes `state`; C++ needs a mutable copy
        converter::convert_children(node_with_children, child_state, cache, g);
        if (g.has_children()) {
            patt.root->children.push_back(
                usvg::Node{std::make_shared<usvg::Group>(std::move(g))});
            children_ok = true;
        }
    } else {
        converter::State child_state = state;
        converter::convert_children(node_with_children, child_state, cache, *patt.root);
        children_ok = patt.root->has_children();
    }
    if (!children_ok) return std::nullopt;

    update_paint_servers(*patt.root, usvg::Transform::identity(), std::nullopt, std::nullopt,
                         cache);

    ServerOrColor out;
    out.kind = ServerOrColor::Kind::Server;
    out.server.kind = usvg::Paint::Kind::Pattern;
    out.server.pattern = std::make_shared<usvg::Pattern>(std::move(patt));
    return out;
}

std::optional<ServerOrColor> convert(const svgtree::Node& node, const converter::State& state,
                                     converter::Cache& cache) {    // Check for existing.
    if (cache.svg_doc) {
        auto it = cache.paint.find(std::string(node.element_id()));
        if (it != cache.paint.end()) {
            ServerOrColor out;
            out.kind = ServerOrColor::Kind::Server;
            out.server = it->second;
            return out;
        }
    }

    // Unwrap is safe, because we already checked for is_paint_server().
    std::optional<ServerOrColor> paint;
    switch (node.tag_name().value()) {
        case svgtree::EId::LinearGradient: paint = convert_linear(node, state); break;
        case svgtree::EId::RadialGradient: paint = convert_radial(node, state); break;
        case svgtree::EId::Pattern: paint = convert_pattern(node, state, cache); break;
        default: break;
    }

    if (paint && paint->kind == ServerOrColor::Kind::Server) {
        cache.paint.insert_or_assign(std::string(node.element_id()), paint->server);
    }

    return paint;
}

// Port of paint_server.rs Paint::units().
usvg::Units paint_units(const usvg::Paint& paint) {
    switch (paint.kind) {
        case usvg::Paint::Kind::Color: return usvg::Units::UserSpaceOnUse;
        case usvg::Paint::Kind::LinearGradient: return paint.linear_gradient->base.units;
        case usvg::Paint::Kind::RadialGradient: return paint.radial_gradient->base.units;
        case usvg::Paint::Kind::Pattern: return paint.pattern->units;
    }
    return usvg::Units::UserSpaceOnUse;
}

// Port of paint_server.rs Paint::content_units().
usvg::Units paint_content_units(const usvg::Paint& paint) {
    if (paint.kind == usvg::Paint::Kind::Pattern) return paint.pattern->content_units;
    return usvg::Units::UserSpaceOnUse;
}

namespace {

// Port of paint_server.rs push_pattern_transform.
// TODO (as in Rust): abs_transform is not updated in descendants.
static void push_pattern_transform(usvg::Group& root, usvg::Transform transform) {
    usvg::Group g = std::move(root);
    g.transform = transform;
    g.abs_transform = transform;
    root = usvg::Group::empty();
    root.children.push_back(usvg::Node{std::make_shared<usvg::Group>(std::move(g))});
}

// Port of paint_server.rs uses_object_bounding_box.
bool uses_object_bounding_box(const usvg::Paint& paint) {
    return paint_units(paint) == usvg::Units::ObjectBoundingBox ||
           paint_content_units(paint) == usvg::Units::ObjectBoundingBox;
}

} // namespace

// Port of paint_server.rs Paint::to_user_coordinates.
// Converts gradient/pattern coordinates from ObjectBoundingBox to user space
// by pre-scaling with the shape bbox. Patterns are TODO (no pattern parsing yet).
static bool paint_to_user_coordinates(usvg::Paint& paint, const usvg::Rect& bbox,
                                      converter::Cache& cache) {
    std::optional<usvg::NonZeroRect> nz_bbox = bbox.to_non_zero_rect();
    if (!nz_bbox) {
        return false; // "on zero-sized shapes is not allowed"
    }

    usvg::Transform bbox_ts = usvg::Transform::from_bbox(*nz_bbox);

    switch (paint.kind) {
        case usvg::Paint::Kind::Color:
            break; // unreachable
        case usvg::Paint::Kind::LinearGradient: {
            auto lg = paint.linear_gradient;
            // Clone-then-replace: the cache may hold the same shared_ptr.
            auto copy = std::make_shared<usvg::LinearGradient>(*lg);
            copy->base.transform = lg->base.transform.post_concat(bbox_ts);
            copy->base.units = usvg::Units::UserSpaceOnUse;
            copy->base.id = cache.gen_linear_gradient_id();
            paint.linear_gradient = std::move(copy);
            break;
        }
        case usvg::Paint::Kind::RadialGradient: {
            auto rg = paint.radial_gradient;
            auto copy = std::make_shared<usvg::RadialGradient>(*rg);
            copy->base.transform = rg->base.transform.post_concat(bbox_ts);
            copy->base.units = usvg::Units::UserSpaceOnUse;
            copy->base.id = cache.gen_radial_gradient_id();
            paint.radial_gradient = std::move(copy);
            break;
        }
        case usvg::Paint::Kind::Pattern: {
            auto patt = paint.pattern;
            auto rect = patt->units == usvg::Units::ObjectBoundingBox
                            ? patt->rect.bbox_transform(*nz_bbox)
                            : patt->rect;

            // Rust uses `Arc::get_mut` to mutate in place when it is the only owner.
            // A clone-then-replace would always copy; only copy when actually shared.
            bool unique = patt.use_count() == 1;
            if (unique) {
                patt->rect = rect;
                patt->units = usvg::Units::UserSpaceOnUse;

                if (patt->content_units == usvg::Units::ObjectBoundingBox && !patt->view_box) {
                    // No need to shift patterns.
                    auto transform = usvg::Transform::from_scale((*nz_bbox).width(),
                                                                (*nz_bbox).height());
                    push_pattern_transform(*patt->root, transform);
                }

                if (patt->view_box) {
                    push_pattern_transform(*patt->root, patt->view_box->to_transform(rect.size()));
                }

                patt->content_units = usvg::Units::UserSpaceOnUse;
            } else {
                auto root = std::make_shared<usvg::Group>(*patt->root);
                if (patt->content_units == usvg::Units::ObjectBoundingBox && !patt->view_box) {
                    // No need to shift patterns.
                    auto transform = usvg::Transform::from_scale((*nz_bbox).width(),
                                                                (*nz_bbox).height());
                    push_pattern_transform(*root, transform);
                }

                if (patt->view_box) {
                    push_pattern_transform(*root,
                                           patt->view_box->to_transform(rect.size()));
                }

                auto copy = std::make_shared<usvg::Pattern>(*patt);
                copy->id = cache.gen_pattern_id();
                copy->units = usvg::Units::UserSpaceOnUse;
                copy->content_units = usvg::Units::UserSpaceOnUse;
                copy->transform = patt->transform;
                copy->rect = rect;
                copy->view_box = patt->view_box;
                copy->root = std::move(root);
                paint.pattern = std::move(copy);
            }
            break;
        }
    }
    return true;
}

// Port of paint_server.rs process_context_paint.
// The idea is the following: We have a certain context element that has
// a transform A, and further below in the tree we have for example a path
// whose paint has a transform C. In order to get from A to C, there is some
// transformation matrix B such that A x B = C. We now need to figure out
// a way to get from C back to A, so that the transformation of the paint
// matches the one from the context element, even if B was applied. How
// do we do that? We calculate CxB^(-1), which will overall then have
// the same effect as A. How do we calculate B^(-1)?
// --> (A^(-1)xC)^(-1)
static std::optional<int> process_context_paint(usvg::Paint& paint,
                                                usvg::Transform context_transform,
                                                usvg::Transform path_transform,
                                                converter::Cache& cache) {
    auto ctx_inv = context_transform.invert();
    if (!ctx_inv) return std::nullopt;
    auto c = ctx_inv->pre_concat(path_transform);
    auto tmp = c.invert();
    if (!tmp) return std::nullopt;
    usvg::Transform rev_transform = *tmp;

    switch (paint.kind) {
        case usvg::Paint::Kind::Color:
            break;
        case usvg::Paint::Kind::LinearGradient: {
            auto lg = paint.linear_gradient;
            auto copy = std::make_shared<usvg::LinearGradient>(*lg);
            copy->base.transform = lg->base.transform.post_concat(rev_transform);
            copy->base.id = cache.gen_linear_gradient_id();
            paint.linear_gradient = std::move(copy);
            break;
        }
        case usvg::Paint::Kind::RadialGradient: {
            auto rg = paint.radial_gradient;
            auto copy = std::make_shared<usvg::RadialGradient>(*rg);
            copy->base.transform = rg->base.transform.post_concat(rev_transform);
            copy->base.id = cache.gen_radial_gradient_id();
            paint.radial_gradient = std::move(copy);
            break;
        }
        case usvg::Paint::Kind::Pattern: {
            auto patt = paint.pattern;
            auto copy = std::make_shared<usvg::Pattern>(*patt);
            copy->transform = patt->transform.post_concat(rev_transform);
            copy->id = cache.gen_pattern_id();
            paint.pattern = std::move(copy);
            break;
        }
    }

    return 0;
}

// Port of paint_server.rs process_fill.
static void process_fill(std::optional<usvg::Fill>& fill, usvg::Transform path_transform,
                         usvg::Transform context_transform,
                         std::optional<usvg::Rect> context_bbox,
                         std::optional<usvg::Rect> bbox, converter::Cache& cache) {
    bool ok = false;
    if (fill) {
        // Path context elements (i.e. for markers) have already been resolved,
        // so we only care about use nodes.
        bool has_context = fill->context_element.has_value() &&
                           *fill->context_element == usvg::ContextElement::UseNode;
        ok = process_paint(fill->paint, has_context, context_transform, context_bbox,
                           path_transform, bbox, cache);
    }
    if (!ok) fill = std::nullopt;
}

// Port of paint_server.rs process_stroke.
static void process_stroke(std::optional<usvg::Stroke>& stroke, usvg::Transform path_transform,
                           usvg::Transform context_transform,
                           std::optional<usvg::Rect> context_bbox,
                           std::optional<usvg::Rect> bbox, converter::Cache& cache) {
    bool ok = false;
    if (stroke) {
        bool has_context = stroke->context_element.has_value() &&
                           *stroke->context_element == usvg::ContextElement::UseNode;
        ok = process_paint(stroke->paint, has_context, context_transform, context_bbox,
                           path_transform, bbox, cache);
    }
    if (!ok) stroke = std::nullopt;
}

// Port of paint_server.rs uses_context_bbox.
static bool uses_context_bbox(const usvg::Group& group) {
    auto uses = [](const usvg::Paint& paint, std::optional<usvg::ContextElement> ctx) {
        return ctx.has_value() && *ctx == usvg::ContextElement::UseNode &&
               uses_object_bounding_box(paint);
    };
    for (const usvg::Node& child : group.children) {
        if (auto g = std::get_if<std::shared_ptr<usvg::Group>>(&child.v)) {
            // A nested `use` element is the context element of its own children.
            if (*g && !(*g)->is_context_element && uses_context_bbox(**g)) return true;
        } else if (auto p = std::get_if<std::shared_ptr<usvg::Path>>(&child.v)) {
            if (!*p) continue;
            const auto& path = **p;
            if (path.fill && uses(path.fill->paint, path.fill->context_element)) return true;
            if (path.stroke && uses(path.stroke->paint, path.stroke->context_element)) return true;
        } else if (auto i = std::get_if<std::shared_ptr<usvg::Image>>(&child.v)) {
            if (!*i) continue;
            const auto& image = **i;
            if (image.kind.kind == usvg::ImageKindKind::SVG && image.kind.svg &&
                uses_context_bbox(*image.kind.svg->root)) {
                return true;
            }
        } else if (auto t = std::get_if<std::shared_ptr<usvg::Text>>(&child.v)) {
            if (!*t) continue;
            // A text span's fill/stroke or any of its decorations can be a
            // `use` context paint, in which case the group needs its bbox.
            const auto fill_uses = [&](const std::optional<usvg::Fill>& fill) {
                return fill && uses(fill->paint, fill->context_element);
            };
            const auto stroke_uses = [&](const std::optional<usvg::Stroke>& stroke) {
                return stroke && uses(stroke->paint, stroke->context_element);
            };
            const auto decoration_uses = [&](const std::optional<usvg::TextDecorationStyle>& st) {
                return st && (fill_uses(st->fill) || stroke_uses(st->stroke));
            };
            for (const auto& chunk : (*t)->chunks) {
                for (const auto& span : chunk.spans) {
                    if (fill_uses(span.fill) || stroke_uses(span.stroke) ||
                        decoration_uses(span.decoration.underline) ||
                        decoration_uses(span.decoration.overline) ||
                        decoration_uses(span.decoration.line_through)) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// Port of paint_server.rs process_text_decoration.
static void process_text_decoration(std::optional<usvg::TextDecorationStyle>& style,
                                    std::optional<usvg::Rect> bbox, converter::Cache& cache) {
    if (!style) return;
    process_fill(style->fill, usvg::Transform::identity(), usvg::Transform::identity(),
                 std::nullopt, bbox, cache);
    process_stroke(style->stroke, usvg::Transform::identity(), usvg::Transform::identity(),
                   std::nullopt, bbox, cache);
}

// Port of paint_server.rs process_paint.
bool process_paint(usvg::Paint& paint, bool has_context, usvg::Transform context_transform,
                   std::optional<usvg::Rect> context_bbox, usvg::Transform path_transform,
                   std::optional<usvg::Rect> bbox, converter::Cache& cache) {
    if (uses_object_bounding_box(paint)) {
        const std::optional<usvg::Rect>& b = has_context ? context_bbox : bbox;
        if (!b) return false;

        if (!paint_to_user_coordinates(paint, *b, cache)) return false;
    }

    if (has_context) {
        process_context_paint(paint, context_transform, path_transform, cache);
    }

    return true;
}

// Port of paint_server.rs node_to_user_coordinates.
static void node_to_user_coordinates(usvg::Node& node, usvg::Transform context_transform,
                                     std::optional<usvg::Rect> context_bbox,
                                     std::optional<usvg::Rect> text_bbox,
                                     converter::Cache& cache);

// Port of paint_server.rs update_paint_servers.
void update_paint_servers(usvg::Group& group, usvg::Transform context_transform,
                          std::optional<usvg::Rect> context_bbox,
                          std::optional<usvg::Rect> text_bbox, converter::Cache& cache) {
    // Set context transform and bbox if applicable if the
    // current group is a use node.
    if (group.is_context_element) {
        auto bbox = uses_context_bbox(group) ? group.bounding_box() : std::nullopt;
        context_transform = group.abs_transform;
        context_bbox = bbox;
    }

    for (usvg::Node& child : group.children) {
        node_to_user_coordinates(child, context_transform, context_bbox, text_bbox, cache);
    }
}

// Port of paint_server.rs node_to_user_coordinates.
static void node_to_user_coordinates(usvg::Node& node, usvg::Transform context_transform,
                                     std::optional<usvg::Rect> context_bbox,
                                     std::optional<usvg::Rect> text_bbox,
                                     converter::Cache& cache) {
    if (auto g = std::get_if<std::shared_ptr<usvg::Group>>(&node.v)) {
        if (*g) update_paint_servers(**g, context_transform, context_bbox, text_bbox, cache);
    } else if (auto p = std::get_if<std::shared_ptr<usvg::Path>>(&node.v)) {
        if (!*p) return;
        usvg::Path& path = **p;

        // Paths inside `Text::flattened` are special and must use text's
        // bounding box instead of their own.
        auto uses_bbox = [](const usvg::Paint& paint,
                            std::optional<usvg::ContextElement> context_element) {
            return !(context_element.has_value() &&
                     *context_element == usvg::ContextElement::UseNode) &&
                   uses_object_bounding_box(paint);
        };
        bool fill_uses_bbox = path.fill && uses_bbox(path.fill->paint, path.fill->context_element);
        bool stroke_uses_bbox =
            path.stroke && uses_bbox(path.stroke->paint, path.stroke->context_element);
        std::optional<usvg::Rect> bbox;
        if (fill_uses_bbox || stroke_uses_bbox) {
            bbox = text_bbox ? text_bbox : path.data->compute_tight_bounds();
        }

        process_fill(path.fill, path.abs_transform, context_transform, context_bbox, bbox, cache);
        process_stroke(path.stroke, path.abs_transform, context_transform, context_bbox, bbox,
                       cache);
    } else if (auto i = std::get_if<std::shared_ptr<usvg::Image>>(&node.v)) {
        if (!*i) return;
        if ((*i)->kind.kind == usvg::ImageKindKind::SVG && (*i)->kind.svg) {
            update_paint_servers(*(*i)->kind.svg->root, context_transform, context_bbox,
                                 std::nullopt, cache);
        }
    } else if (auto t = std::get_if<std::shared_ptr<usvg::Text>>(&node.v)) {
        if (!*t) return;
        usvg::Text& text = **t;

        // By the SVG spec a `tspan` has no bbox of its own: both the tspan and
        // the flattened glyphs resolve `objectBoundingBox` against the parent
        // `text` bbox.
        const std::optional<usvg::Rect> bbox = text.bounding_box;

        // 1. The fills/strokes of the original span elements.
        for (auto& chunk : text.chunks) {
            for (auto& span : chunk.spans) {
                process_fill(span.fill, text.abs_transform, context_transform, context_bbox, bbox,
                             cache);
                process_stroke(span.stroke, text.abs_transform, context_transform, context_bbox,
                               bbox, cache);
                process_text_decoration(span.decoration.underline, bbox, cache);
                process_text_decoration(span.decoration.overline, bbox, cache);
                process_text_decoration(span.decoration.line_through, bbox, cache);
            }
        }

        // 2. The fills/strokes of the layouted spans (glyphs and decorations).
        if (text.layouted) {
            for (auto& span : *text.layouted) {
                process_fill(span.fill, text.abs_transform, context_transform, context_bbox, bbox,
                             cache);
                process_stroke(span.stroke, text.abs_transform, context_transform, context_bbox,
                               bbox, cache);

                const auto process_decoration = [&](std::optional<usvg::Path>& path) {
                    if (!path) return;
                    process_fill(path->fill, text.abs_transform, context_transform, context_bbox,
                                 bbox, cache);
                    process_stroke(path->stroke, text.abs_transform, context_transform,
                                   context_bbox, bbox, cache);
                };
                process_decoration(span.overline);
                process_decoration(span.underline);
                process_decoration(span.line_through);
            }
        }

        // 3. The fill/stroke of the outlined glyph paths.
        if (text.flattened) {
            update_paint_servers(*text.flattened, context_transform, context_bbox, bbox, cache);
        }
    }
}

} // namespace usvg::parser::paint_server
