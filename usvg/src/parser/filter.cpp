// Port of usvg/src/parser/filter.rs

#include "parser/filter.hpp"

#include <variant>

#include "parser/paint_server.hpp"
#include "parser/image.hpp"
#include "parser/svgtree/names.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/aspect_ratio.hpp"
#include "svgtypes/src/color.hpp"
#include "svgtypes/src/filter_functions.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/length.hpp"
#include "svgtypes/src/number.hpp"
#include "tiny-skia-path/src/size.hpp"
#include "tree/filter.hpp"
#include "tree/mod.hpp"
#include "tree/text.hpp"

namespace usvg::parser::filter {

namespace {

using FNode = filtra_types::Node<Group>;
using FFilter = filtra_types::Filter<Group>;
using Results = std::vector<std::optional<std::string>>;

// ---------------------------------------------------------------------------
// FromValue / attribute helpers (svgtree/mod.rs `FromValue` impls used here).
// ---------------------------------------------------------------------------

// FromValue for ColorInterpolation (filter.rs).
std::optional<filtra_types::ColorInterpolation> parse_color_interpolation(std::string_view v) {
    if (v == "sRGB") return filtra_types::ColorInterpolation::Srgb;
    if (v == "linearRGB") return filtra_types::ColorInterpolation::LinearRgb;
    return std::nullopt;
}

// FromValue for f32.
std::optional<float> attribute_f32(const svgtree::Node& node, svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return std::nullopt;
    auto n = svgtypes::Number::from_str(*v);
    if (!n.is_ok()) return std::nullopt;
    return static_cast<float>(n.unwrap().value);
}

// FromValue for Vec<f32>.
std::optional<std::vector<float>> attribute_number_list(const svgtree::Node& node,
                                                        svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return std::nullopt;

    std::vector<float> list;
    svgtypes::NumberListParser parser(*v);
    while (auto item = parser.next()) {
        if (!item->is_ok()) return std::nullopt;
        list.push_back(static_cast<float>(item->unwrap()));
    }
    return list;
}

// FromValue for svgtypes::Color (with `currentColor` resolution).
std::optional<svgtypes::Color> attribute_color(const svgtree::Node& node, svgtree::AId aid) {
    auto value = node.attribute(aid);
    if (!value) return std::nullopt;

    if (*value != "currentColor") {
        auto c = svgtypes::color_from_str(*value);
        if (!c.is_ok()) return std::nullopt;
        return c.unwrap();
    }

    // In `color`, `currentColor` resolves to the inherited value.
    std::optional<std::string_view> color;
    if (aid == svgtree::AId::Color) {
        auto parent = node.parent_element();
        if (!parent.is_null()) color = parent.find_attribute(svgtree::AId::Color);
    } else {
        color = node.find_attribute(svgtree::AId::Color);
    }

    if (color) {
        auto c = svgtypes::color_from_str(*color);
        if (c.is_ok()) return c.unwrap();
    }
    return svgtypes::Color::black();
}

// FromValue for Opacity: percent -> /100, unitless -> clamp, else fail.
std::optional<Opacity> attribute_opacity(const svgtree::Node& node, svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return std::nullopt;
    auto l = svgtypes::length_from_str(*v);
    if (!l.is_ok()) return std::nullopt;
    const svgtypes::Length& length = l.unwrap();
    if (length.unit == svgtypes::LengthUnit::Percent) {
        Opacity o;
        o.value = tiny_skia_path::NormalizedF32::new_clamped(
            static_cast<float>(length.number) / 100.0f).get();
        return o;
    }
    if (length.unit == svgtypes::LengthUnit::None) {
        Opacity o;
        o.value = tiny_skia_path::NormalizedF32::new_clamped(
            static_cast<float>(length.number)).get();
        return o;
    }
    return std::nullopt;
}

// FromValue for svgtypes::AspectRatio.
std::optional<svgtypes::AspectRatio> attribute_aspect_ratio(const svgtree::Node& node,
                                                            svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return std::nullopt;
    auto a = svgtypes::aspect_ratio_from_str(*v);
    if (!a.is_ok()) return std::nullopt;
    return a.unwrap();
}

// FromValue for SvgNode (FuncIRI / IRI resolution).
svgtree::Node attribute_node(const svgtree::Node& node, svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return svgtree::Node();

    std::string_view id;
    if (aid == svgtree::AId::Href) {
        auto iri = svgtypes::IRI::from_str(*v);
        if (!iri.is_ok()) return svgtree::Node();
        id = iri.unwrap().value;
    } else {
        auto iri = svgtypes::FuncIRI::from_str(*v);
        if (!iri.is_ok()) return svgtree::Node();
        id = iri.unwrap().value;
    }
    return node.document()->element_by_id(id);
}

// Port of converter.rs SvgNode::convert_length.
float node_convert_length(const svgtree::Node& node, svgtree::AId aid, usvg::Units units,
                          const converter::State& state, svgtypes::Length def) {
    svgtypes::Length length = def;
    if (auto a = node.attribute(aid)) {
        auto l = svgtypes::length_from_str(*a);
        if (l.is_ok()) length = l.unwrap();
    }
    return usvg::parser::units::convert_length(length, node, aid, units, state);
}

// Port of filter.rs convert_rect.
filtra_types::Rect convert_rect(const NonZeroRect& rect) {
    return filtra_types::Rect::from_ltrb(rect.left(), rect.top(), rect.right(), rect.bottom());
}

// Port of filter.rs convert_color.
filtra_types::Color convert_color(const svgtypes::Color& color) {
    return filtra_types::Color::new_(static_cast<float>(color.red) / 255.0f,
                                     static_cast<float>(color.green) / 255.0f,
                                     static_cast<float>(color.blue) / 255.0f,
                                     static_cast<float>(color.alpha) / 255.0f);
}

// FromValue for crate::BlendMode (used by `feBlend`'s `mode`).
std::optional<filtra_types::BlendMode> parse_blend_mode(std::string_view value) {
    if (value == "normal") return filtra_types::BlendMode::Normal;
    if (value == "multiply") return filtra_types::BlendMode::Multiply;
    if (value == "screen") return filtra_types::BlendMode::Screen;
    if (value == "overlay") return filtra_types::BlendMode::Overlay;
    if (value == "darken") return filtra_types::BlendMode::Darken;
    if (value == "lighten") return filtra_types::BlendMode::Lighten;
    if (value == "color-dodge") return filtra_types::BlendMode::ColorDodge;
    if (value == "color-burn") return filtra_types::BlendMode::ColorBurn;
    if (value == "hard-light") return filtra_types::BlendMode::HardLight;
    if (value == "soft-light") return filtra_types::BlendMode::SoftLight;
    if (value == "difference") return filtra_types::BlendMode::Difference;
    if (value == "exclusion") return filtra_types::BlendMode::Exclusion;
    if (value == "hue") return filtra_types::BlendMode::Hue;
    if (value == "saturation") return filtra_types::BlendMode::Saturation;
    if (value == "color") return filtra_types::BlendMode::Color;
    if (value == "luminosity") return filtra_types::BlendMode::Luminosity;
    return std::nullopt;
}

// Port of `SvgBlendMode -> filtra_types::BlendMode` in convert_blend.
filtra_types::BlendMode convert_blend_mode(usvg::BlendMode mode) {
    switch (mode) {
        case usvg::BlendMode::Normal:
        case usvg::BlendMode::PlusLighter: return filtra_types::BlendMode::Normal;
        case usvg::BlendMode::Multiply: return filtra_types::BlendMode::Multiply;
        case usvg::BlendMode::Screen: return filtra_types::BlendMode::Screen;
        case usvg::BlendMode::Overlay: return filtra_types::BlendMode::Overlay;
        case usvg::BlendMode::Darken: return filtra_types::BlendMode::Darken;
        case usvg::BlendMode::Lighten: return filtra_types::BlendMode::Lighten;
        case usvg::BlendMode::ColorDodge: return filtra_types::BlendMode::ColorDodge;
        case usvg::BlendMode::ColorBurn: return filtra_types::BlendMode::ColorBurn;
        case usvg::BlendMode::HardLight: return filtra_types::BlendMode::HardLight;
        case usvg::BlendMode::SoftLight: return filtra_types::BlendMode::SoftLight;
        case usvg::BlendMode::Difference: return filtra_types::BlendMode::Difference;
        case usvg::BlendMode::Exclusion: return filtra_types::BlendMode::Exclusion;
        case usvg::BlendMode::Hue: return filtra_types::BlendMode::Hue;
        case usvg::BlendMode::Saturation: return filtra_types::BlendMode::Saturation;
        case usvg::BlendMode::Color: return filtra_types::BlendMode::Color;
        case usvg::BlendMode::Luminosity: return filtra_types::BlendMode::Luminosity;
    }
    return filtra_types::BlendMode::Normal;
}

// FromValue for crate::BlendMode applied to `feBlend mode`.
usvg::BlendMode attribute_svg_blend_mode(const svgtree::Node& node, svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return usvg::BlendMode::Normal;
    // `plus-lighter` is only valid for `mix-blend-mode`; for `feBlend` it fails
    // to parse and falls back to the default.
    if (*v == "plus-lighter") return usvg::BlendMode::Normal;
    if (*v == "multiply") return usvg::BlendMode::Multiply;
    if (*v == "screen") return usvg::BlendMode::Screen;
    if (*v == "overlay") return usvg::BlendMode::Overlay;
    if (*v == "darken") return usvg::BlendMode::Darken;
    if (*v == "lighten") return usvg::BlendMode::Lighten;
    if (*v == "color-dodge") return usvg::BlendMode::ColorDodge;
    if (*v == "color-burn") return usvg::BlendMode::ColorBurn;
    if (*v == "hard-light") return usvg::BlendMode::HardLight;
    if (*v == "soft-light") return usvg::BlendMode::SoftLight;
    if (*v == "difference") return usvg::BlendMode::Difference;
    if (*v == "exclusion") return usvg::BlendMode::Exclusion;
    if (*v == "hue") return usvg::BlendMode::Hue;
    if (*v == "saturation") return usvg::BlendMode::Saturation;
    if (*v == "color") return usvg::BlendMode::Color;
    if (*v == "luminosity") return usvg::BlendMode::Luminosity;
    return usvg::BlendMode::Normal;
}

// Port of filter.rs resolve_input.
filtra_types::Input resolve_input(const svgtree::Node& node, svgtree::AId aid,
                                  const Results& results) {
    // Without `in`, or with an `in` that references an unknown `result`, the
    // input is the result of the previous primitive, or `SourceGraphic` for the
    // first one.
    auto previous = [&results]() -> filtra_types::Input {
        if (results.empty()) return filtra_types::Input::source_graphic();
        return filtra_types::Input::result(results.size() - 1);
    };

    auto value = node.attribute(aid);
    if (!value) return previous();

    std::string_view name = *value;
    if (name == "SourceGraphic") return filtra_types::Input::source_graphic();
    if (name == "SourceAlpha") return filtra_types::Input::source_alpha();
    if (name == "BackgroundImage" || name == "BackgroundAlpha" ||
        name == "FillPaint" || name == "StrokePaint") {
        // log::warn!("{} filter input isn't supported and not planed.", name);
        return filtra_types::Input::source_graphic();
    }

    for (size_t i = results.size(); i-- > 0;) {
        if (results[i] && *results[i] == name) {
            return filtra_types::Input::result(i);
        }
    }
    return previous();
}

// A malformed filter primitive produces transparent black. Unlike a transparent
// `feFlood`, a zero color matrix keeps the input that the default subregion is
// derived from.
FNode transparent_black(const svgtree::Node& fe, const Results& results) {
    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    filtra_types::ColorMatrix cm;
    cm.v = filtra_types::ColorMatrix::Matrix{{0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                              0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                              0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                              0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
    return FNode::new_(filtra_types::Primitive<Group>{std::move(cm)}, {input});
}

// Port of filter.rs convert_blend.
FNode convert_blend(const svgtree::Node& fe, const Results& results) {
    filtra_types::BlendMode mode =
        convert_blend_mode(attribute_svg_blend_mode(fe, svgtree::AId::Mode));
    (void)parse_blend_mode; // FromValue helper kept for parity documentation.

    filtra_types::Input input1 = resolve_input(fe, svgtree::AId::In, results);
    filtra_types::Input input2 = resolve_input(fe, svgtree::AId::In2, results);

    filtra_types::Blend blend;
    blend.mode = mode;
    blend.no_composite = false;
    return FNode::new_(filtra_types::Primitive<Group>{blend}, {input1, input2});
}

// Port of filter.rs convert_color_matrix_kind.
std::optional<filtra_types::ColorMatrix> convert_color_matrix_kind(const svgtree::Node& fe) {
    auto type = fe.attribute(svgtree::AId::Type);

    if (type && *type == "saturate") {
        if (auto list = attribute_number_list(fe, svgtree::AId::Values)) {
            filtra_types::ColorMatrix cm;
            cm.v = filtra_types::ColorMatrix::Saturate{list->empty() ? 1.0f : (*list)[0]};
            return cm;
        }
    } else if (type && *type == "hueRotate") {
        if (auto list = attribute_number_list(fe, svgtree::AId::Values)) {
            filtra_types::ColorMatrix cm;
            cm.v = filtra_types::ColorMatrix::HueRotate{list->empty() ? 0.0f : (*list)[0]};
            return cm;
        }
    } else if (type && *type == "luminanceToAlpha") {
        filtra_types::ColorMatrix cm;
        cm.v = filtra_types::ColorMatrix::LuminanceToAlpha{};
        return cm;
    } else {
        // Fallback to `matrix`.
        if (auto list = attribute_number_list(fe, svgtree::AId::Values)) {
            if (list->size() == 20) {
                filtra_types::ColorMatrix cm;
                std::array<float, 20> m{};
                std::copy(list->begin(), list->end(), m.begin());
                cm.v = filtra_types::ColorMatrix::Matrix{m};
                return cm;
            }
        }
    }
    return std::nullopt;
}

// Port of filter.rs convert_color_matrix.
FNode convert_color_matrix(const svgtree::Node& fe, const Results& results) {
    filtra_types::ColorMatrix matrix;
    if (auto kind = convert_color_matrix_kind(fe)) matrix = *kind;

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{std::move(matrix)}, {input});
}

// Port of filter.rs convert_transfer_function.
std::optional<filtra_types::TransferFunction> convert_transfer_function(const svgtree::Node& node) {
    auto type = node.attribute(svgtree::AId::Type);
    if (!type) return std::nullopt;

    filtra_types::TransferFunction tf;
    if (*type == "identity") {
        tf.v = filtra_types::TransferFunction::Identity{};
        return tf;
    }
    if (*type == "table") {
        filtra_types::TransferFunction::Table t;
        if (auto values = attribute_number_list(node, svgtree::AId::TableValues)) t.values = *values;
        tf.v = std::move(t);
        return tf;
    }
    if (*type == "discrete") {
        filtra_types::TransferFunction::Discrete d;
        if (auto values = attribute_number_list(node, svgtree::AId::TableValues)) d.values = *values;
        tf.v = std::move(d);
        return tf;
    }
    if (*type == "linear") {
        filtra_types::TransferFunction::Linear l;
        l.slope = attribute_f32(node, svgtree::AId::Slope).value_or(1.0f);
        l.intercept = attribute_f32(node, svgtree::AId::Intercept).value_or(0.0f);
        tf.v = l;
        return tf;
    }
    if (*type == "gamma") {
        filtra_types::TransferFunction::Gamma g;
        g.amplitude = attribute_f32(node, svgtree::AId::Amplitude).value_or(1.0f);
        g.exponent = attribute_f32(node, svgtree::AId::Exponent).value_or(1.0f);
        g.offset = attribute_f32(node, svgtree::AId::Offset).value_or(0.0f);
        tf.v = g;
        return tf;
    }
    return std::nullopt;
}

// Port of filter.rs convert_component_transfer.
FNode convert_component_transfer(const svgtree::Node& fe, const Results& results) {
    filtra_types::ComponentTransfer transfer;

    for (const svgtree::Node& child : fe.children()) {
        if (!child.is_element()) continue;
        auto func = convert_transfer_function(child);
        if (!func) continue;
        auto tag_name = child.tag_name();
        if (!tag_name) continue;
        switch (*tag_name) {
            case svgtree::EId::FeFuncR: transfer.red = *func; break;
            case svgtree::EId::FeFuncG: transfer.green = *func; break;
            case svgtree::EId::FeFuncB: transfer.blue = *func; break;
            case svgtree::EId::FeFuncA: transfer.alpha = *func; break;
            default: break;
        }
    }

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{std::move(transfer)}, {input});
}

// Port of filter.rs convert_composite.
FNode convert_composite(const svgtree::Node& fe, const Results& results) {
    filtra_types::CompositeOperator op = filtra_types::CompositeOperator::over();
    std::string_view op_name = "over";
    if (auto v = fe.attribute(svgtree::AId::Operator)) op_name = *v;

    if (op_name == "in") {
        op = filtra_types::CompositeOperator{filtra_types::CompositeOperator::Kind::In};
    } else if (op_name == "out") {
        op = filtra_types::CompositeOperator{filtra_types::CompositeOperator::Kind::Out};
    } else if (op_name == "atop") {
        op = filtra_types::CompositeOperator{filtra_types::CompositeOperator::Kind::Atop};
    } else if (op_name == "xor") {
        op = filtra_types::CompositeOperator{filtra_types::CompositeOperator::Kind::Xor};
    } else if (op_name == "lighter") {
        op = filtra_types::CompositeOperator{filtra_types::CompositeOperator::Kind::Lighter};
    } else if (op_name == "arithmetic") {
        op = filtra_types::CompositeOperator::arithmetic(
            attribute_f32(fe, svgtree::AId::K1).value_or(0.0f),
            attribute_f32(fe, svgtree::AId::K2).value_or(0.0f),
            attribute_f32(fe, svgtree::AId::K3).value_or(0.0f),
            attribute_f32(fe, svgtree::AId::K4).value_or(0.0f));
    }

    filtra_types::Input input1 = resolve_input(fe, svgtree::AId::In, results);
    filtra_types::Input input2 = resolve_input(fe, svgtree::AId::In2, results);

    filtra_types::Composite composite;
    composite.op = op;
    return FNode::new_(filtra_types::Primitive<Group>{composite}, {input1, input2});
}

// Port of filter.rs convert_number_optional_number.
std::optional<std::pair<float, float>> convert_number_optional_number(const svgtree::Node& fe,
                                                                     svgtree::AId aid) {
    auto list = attribute_number_list(fe, aid);
    if (!list) return std::nullopt;
    if (list->size() == 1) return std::make_pair((*list)[0], (*list)[0]);
    if (list->size() == 2) return std::make_pair((*list)[0], (*list)[1]);
    return std::nullopt;
}

// Port of filter.rs convert_convolve_matrix.
FNode convert_convolve_matrix(const svgtree::Node& fe, const Results& results) {
    uint32_t order_x = 3;
    uint32_t order_y = 3;
    if (auto order = convert_number_optional_number(fe, svgtree::AId::Order)) {
        if (order->first >= 1.0f && order->second >= 1.0f) {
            order_x = static_cast<uint32_t>(order->first);
            order_y = static_cast<uint32_t>(order->second);
        }
    }

    filtra_types::EdgeMode edge_mode = filtra_types::EdgeMode::Duplicate;
    if (auto v = fe.attribute(svgtree::AId::EdgeMode)) {
        if (*v == "none") edge_mode = filtra_types::EdgeMode::None;
        else if (*v == "wrap") edge_mode = filtra_types::EdgeMode::Wrap;
        else if (*v == "mirror") edge_mode = filtra_types::EdgeMode::Mirror;
        else edge_mode = filtra_types::EdgeMode::Duplicate;
    }

    filtra_types::ConvolveMatrix convolve;
    convolve.order_x = order_x;
    convolve.order_y = order_y;
    if (auto kernel = attribute_number_list(fe, svgtree::AId::KernelMatrix)) {
        convolve.kernel = *kernel;
    }
    convolve.divisor = attribute_f32(fe, svgtree::AId::Divisor);
    convolve.bias = attribute_f32(fe, svgtree::AId::Bias).value_or(0.0f);
    if (auto tx = attribute_f32(fe, svgtree::AId::TargetX)) {
        convolve.target_x = static_cast<int32_t>(*tx);
    }
    if (auto ty = attribute_f32(fe, svgtree::AId::TargetY)) {
        convolve.target_y = static_cast<int32_t>(*ty);
    }
    convolve.edge_mode = edge_mode;
    convolve.kernel_unit_length = std::nullopt;
    convolve.preserve_alpha = fe.attribute(svgtree::AId::PreserveAlpha) == "true";

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{std::move(convolve)}, {input});
}

// Port of filter.rs convert_displacement_map.
FNode convert_displacement_map(const svgtree::Node& fe, const Size& scale,
                              const Results& results) {
    auto parse_channel = [&fe](svgtree::AId aid) {
        auto v = fe.attribute(aid);
        std::string_view name = v.value_or("A");
        if (name == "R") return filtra_types::ColorChannel::R;
        if (name == "G") return filtra_types::ColorChannel::G;
        if (name == "B") return filtra_types::ColorChannel::B;
        return filtra_types::ColorChannel::A;
    };

    // TODO: should probably split scale to scale_x and scale_y
    //       to handle `primitiveUnits=objectBoundingBox` with a non-square bbox.
    float s = (scale.width() + scale.height()) / 2.0f;

    filtra_types::DisplacementMap map;
    map.scale = attribute_f32(fe, svgtree::AId::Scale).value_or(0.0f) * s;
    map.x_channel = parse_channel(svgtree::AId::XChannelSelector);
    map.y_channel = parse_channel(svgtree::AId::YChannelSelector);

    filtra_types::Input input1 = resolve_input(fe, svgtree::AId::In, results);
    filtra_types::Input input2 = resolve_input(fe, svgtree::AId::In2, results);
    return FNode::new_(filtra_types::Primitive<Group>{map}, {input1, input2});
}

// Port of filter.rs convert_flood.
filtra_types::Flood convert_flood(const svgtree::Node& fe) {
    svgtypes::Color color = svgtypes::Color::black();
    if (auto c = attribute_color(fe, svgtree::AId::FloodColor)) color = *c;

    Opacity opacity = Opacity::one();
    if (auto o = attribute_opacity(fe, svgtree::AId::FloodOpacity)) opacity = *o;

    filtra_types::Flood flood;
    flood.color = convert_color(color);
    flood.opacity = opacity.get();
    return flood;
}

// Port of filter.rs convert_drop_shadow.
FNode convert_drop_shadow(const svgtree::Node& fe, const Size& scale, const Results& results) {
    // convert_std_dev_attr(fe, scale, 2.0)
    std::pair<float, float> std_dev = convert_number_optional_number(fe, svgtree::AId::StdDeviation)
        .value_or(std::make_pair(2.0f, 2.0f));
    std_dev = {std_dev.first * scale.width(), std_dev.second * scale.height()};

    filtra_types::Flood flood = convert_flood(fe);

    filtra_types::DropShadow shadow;
    shadow.dx = attribute_f32(fe, svgtree::AId::Dx).value_or(2.0f) * scale.width();
    shadow.dy = attribute_f32(fe, svgtree::AId::Dy).value_or(2.0f) * scale.height();
    shadow.std_dev_x = std_dev.first;
    shadow.std_dev_y = std_dev.second;
    shadow.color = flood.color;
    shadow.opacity = flood.opacity;

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{shadow}, {input});
}

// Port of filter.rs convert_gaussian_blur.
FNode convert_gaussian_blur(const svgtree::Node& fe, const Size& scale, const Results& results) {
    // convert_std_dev_attr(fe, scale, 0.0)
    std::pair<float, float> std_dev = convert_number_optional_number(fe, svgtree::AId::StdDeviation)
        .value_or(std::make_pair(0.0f, 0.0f));
    std_dev = {std_dev.first * scale.width(), std_dev.second * scale.height()};

    filtra_types::GaussianBlur blur;
    blur.std_dev_x = std_dev.first;
    blur.std_dev_y = std_dev.second;
    blur.edge_mode = filtra_types::EdgeMode::None;

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{blur}, {input});
}

std::shared_ptr<Group> convert_image_inner(const svgtree::Node& fe,
                                           const filtra_types::Subregion& subregion,
                                           const NonZeroRect& filter_region,
                                           const converter::State& state,
                                           converter::Cache& cache);

// Port of filter.rs convert_image.
FNode convert_image(const svgtree::Node& fe, const filtra_types::Subregion& subregion,
                    const NonZeroRect& filter_region, const converter::State& state,
                    converter::Cache& cache) {
    auto root = convert_image_inner(fe, subregion, filter_region, state, cache);
    if (root) {
        filtra_types::Primitive<Group> primitive;
        primitive.v = std::move(*root);
        return FNode::new_(std::move(primitive), {});
    }

    filtra_types::Flood flood;
    flood.color = filtra_types::Color::transparent();
    return FNode::new_(filtra_types::Primitive<Group>{flood}, {});
}

// Port of filter.rs convert_image_inner.
std::shared_ptr<Group> convert_image_inner(const svgtree::Node& fe,
                                           const filtra_types::Subregion& subregion,
                                           const NonZeroRect& filter_region,
                                           const converter::State& state,
                                           converter::Cache& cache) {
    // Rust: `fe.find_attribute(AId::ImageRendering).unwrap_or(state.opt.image_rendering)`
    ImageRendering rendering_mode = state.opt->image_rendering;
    if (auto v = fe.find_attribute(svgtree::AId::ImageRendering)) {
        if (*v == "auto" || *v == "optimizeQuality") {
            rendering_mode = ImageRendering::OptimizeQuality;
        } else if (*v == "optimizeSpeed") {
            rendering_mode = ImageRendering::OptimizeSpeed;
        } else if (*v == "smooth") {
            rendering_mode = ImageRendering::Smooth;
        } else if (*v == "high-quality") {
            rendering_mode = ImageRendering::HighQuality;
        } else if (*v == "crisp-edges") {
            rendering_mode = ImageRendering::CrispEdges;
        } else if (*v == "pixelated") {
            rendering_mode = ImageRendering::Pixelated;
        }
    }

    if (svgtree::Node node = attribute_node(fe, svgtree::AId::Href); !node.is_null()) {
        converter::State image_state = state;
        image_state.fe_image_link = true;

        auto root = std::make_shared<Group>();
        converter::convert_element(node, image_state, cache, *root);
        if (!root->has_children()) return nullptr;

        usvg::parser::paint_server::update_paint_servers(
            *root, Transform::identity(), std::nullopt, std::nullopt, cache);

        // Transfer node id from group's child to the group itself if needed.
        if (!root->children.empty()) {
            auto* g = std::get_if<std::shared_ptr<Group>>(&root->children[0].v);
            if (g && *g && !(*g)->children.empty()) {
                Node& child2 = (*g)->children[0];
                (*g)->id = child2.id();
                if (auto* g2 = std::get_if<std::shared_ptr<Group>>(&child2.v)) {
                    if (*g2) (*g2)->id.clear();
                } else if (auto* p2 = std::get_if<std::shared_ptr<Path>>(&child2.v)) {
                    if (*p2) (*p2)->id.clear();
                } else if (auto* i2 = std::get_if<std::shared_ptr<Image>>(&child2.v)) {
                    if (*i2) (*i2)->id.clear();
                } else if (auto* t2 = std::get_if<std::shared_ptr<Text>>(&child2.v)) {
                    if (*t2) (*t2)->id.clear();
                }
            }
        }

        return root;
    }

    // The `xlink:href` points to a raw image.
    auto href = fe.attribute(svgtree::AId::Href);
    if (!href) {
        // log::warn!("The 'feImage' element lacks the 'xlink:href' attribute. Skipped.");
        return nullptr;
    }
    auto img_data = usvg::parser::image::get_href_data(*href, state);
    if (!img_data) return nullptr;
    auto actual_size = img_data->actual_size();
    if (!actual_size) return nullptr;

    // Rust: `fe.attribute(AId::PreserveAspectRatio).unwrap_or_default()`
    svgtypes::AspectRatio aspect;
    if (auto v = fe.attribute(svgtree::AId::PreserveAspectRatio)) {
        auto a = svgtypes::aspect_ratio_from_str(*v);
        if (a.is_ok()) aspect = a.unwrap();
    }

    // The default subregion of `feImage`, which has no inputs, is the filter region.
    auto size = tiny_skia_path::Size::from_wh(
        subregion.width.value_or(filter_region.width()),
        subregion.height.value_or(filter_region.height()));
    if (!size) return nullptr;

    auto root = std::make_shared<Group>();
    usvg::parser::image::convert_inner(*img_data, cache.gen_image_id().get(), true,
                                       rendering_mode, aspect, *actual_size,
                                       size->to_non_zero_rect(0.0f, 0.0f), cache, *root);

    return root;
}

// Port of filter.rs convert_lighting_color.
filtra_types::Color convert_lighting_color(const svgtree::Node& node) {
    svgtypes::Color color = svgtypes::Color::white();
    if (auto c = attribute_color(node, svgtree::AId::LightingColor)) color = *c;
    return convert_color(color);
}

// Port of filter.rs convert_light_source.
std::optional<filtra_types::LightSource> convert_light_source(const svgtree::Node& parent) {
    svgtree::Node child;
    for (const svgtree::Node& n : parent.children()) {
        auto tag = n.tag_name();
        if (!tag) continue;
        if (*tag == svgtree::EId::FeDistantLight || *tag == svgtree::EId::FePointLight ||
            *tag == svgtree::EId::FeSpotLight) {
            child = n;
            break;
        }
    }
    if (child.is_null()) return std::nullopt;

    auto tag = child.tag_name();
    if (!tag) return std::nullopt;

    switch (*tag) {
        case svgtree::EId::FeDistantLight: {
            filtra_types::DistantLight light;
            light.azimuth = attribute_f32(child, svgtree::AId::Azimuth).value_or(0.0f);
            light.elevation = attribute_f32(child, svgtree::AId::Elevation).value_or(0.0f);
            return filtra_types::LightSource{light};
        }
        case svgtree::EId::FePointLight: {
            filtra_types::PointLight light;
            light.x = attribute_f32(child, svgtree::AId::X).value_or(0.0f);
            light.y = attribute_f32(child, svgtree::AId::Y).value_or(0.0f);
            light.z = attribute_f32(child, svgtree::AId::Z).value_or(0.0f);
            return filtra_types::LightSource{light};
        }
        case svgtree::EId::FeSpotLight: {
            filtra_types::SpotLight light;
            light.x = attribute_f32(child, svgtree::AId::X).value_or(0.0f);
            light.y = attribute_f32(child, svgtree::AId::Y).value_or(0.0f);
            light.z = attribute_f32(child, svgtree::AId::Z).value_or(0.0f);
            light.points_at_x = attribute_f32(child, svgtree::AId::PointsAtX).value_or(0.0f);
            light.points_at_y = attribute_f32(child, svgtree::AId::PointsAtY).value_or(0.0f);
            light.points_at_z = attribute_f32(child, svgtree::AId::PointsAtZ).value_or(0.0f);
            light.specular_exponent =
                attribute_f32(child, svgtree::AId::SpecularExponent).value_or(1.0f);
            light.limiting_cone_angle = attribute_f32(child, svgtree::AId::LimitingConeAngle);
            return filtra_types::LightSource{light};
        }
        default: return std::nullopt;
    }
}

// Port of filter.rs convert_diffuse_lighting.
std::optional<FNode> convert_diffuse_lighting(const svgtree::Node& fe, const Results& results) {
    auto light_source = convert_light_source(fe);
    if (!light_source) return std::nullopt;

    filtra_types::DiffuseLighting lighting;
    lighting.surface_scale = attribute_f32(fe, svgtree::AId::SurfaceScale).value_or(1.0f);
    lighting.diffuse_constant = attribute_f32(fe, svgtree::AId::DiffuseConstant).value_or(1.0f);
    lighting.kernel_unit_length = std::nullopt;
    lighting.lighting_color = convert_lighting_color(fe);
    lighting.light_source = std::move(*light_source);

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{std::move(lighting)}, {input});
}

// Port of filter.rs convert_specular_lighting.
std::optional<FNode> convert_specular_lighting(const svgtree::Node& fe, const Results& results) {
    auto light_source = convert_light_source(fe);
    if (!light_source) return std::nullopt;

    filtra_types::SpecularLighting lighting;
    lighting.surface_scale = attribute_f32(fe, svgtree::AId::SurfaceScale).value_or(1.0f);
    lighting.specular_constant = attribute_f32(fe, svgtree::AId::SpecularConstant).value_or(1.0f);
    lighting.specular_exponent = attribute_f32(fe, svgtree::AId::SpecularExponent).value_or(1.0f);
    lighting.kernel_unit_length = std::nullopt;
    lighting.lighting_color = convert_lighting_color(fe);
    lighting.light_source = std::move(*light_source);

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{std::move(lighting)}, {input});
}

// Port of filter.rs convert_merge.
FNode convert_merge(const svgtree::Node& fe, const Results& results) {
    std::vector<filtra_types::Input> inputs;
    for (const svgtree::Node& child : fe.children()) {
        inputs.push_back(resolve_input(child, svgtree::AId::In, results));
    }
    return FNode::new_(filtra_types::Primitive<Group>{filtra_types::Merge{}}, inputs);
}

// Port of filter.rs convert_morphology.
FNode convert_morphology(const svgtree::Node& fe, const Size& scale, const Results& results) {
    filtra_types::MorphologyOperator op = filtra_types::MorphologyOperator::Erode;
    if (auto v = fe.attribute(svgtree::AId::Operator)) {
        if (*v == "dilate") op = filtra_types::MorphologyOperator::Dilate;
    }

    std::pair<float, float> radius = convert_number_optional_number(fe, svgtree::AId::Radius)
        .value_or(std::make_pair(0.0f, 0.0f));

    filtra_types::Morphology morphology;
    morphology.op = op;
    morphology.radius_x = radius.first * scale.width();
    morphology.radius_y = radius.second * scale.height();

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{morphology}, {input});
}

// Port of filter.rs convert_offset.
FNode convert_offset(const svgtree::Node& fe, const Size& scale, const Results& results) {
    filtra_types::Offset offset;
    offset.dx = attribute_f32(fe, svgtree::AId::Dx).value_or(0.0f) * scale.width();
    offset.dy = attribute_f32(fe, svgtree::AId::Dy).value_or(0.0f) * scale.height();

    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{offset}, {input});
}

// Port of filter.rs convert_tile.
FNode convert_tile(const svgtree::Node& fe, const Results& results) {
    filtra_types::Input input = resolve_input(fe, svgtree::AId::In, results);
    return FNode::new_(filtra_types::Primitive<Group>{filtra_types::Tile{}}, {input});
}

// Port of filter.rs convert_turbulence.
FNode convert_turbulence(const svgtree::Node& fe) {
    filtra_types::TurbulenceType kind = filtra_types::TurbulenceType::Turbulence;
    if (auto v = fe.attribute(svgtree::AId::Type)) {
        if (*v == "fractalNoise") kind = filtra_types::TurbulenceType::FractalNoise;
    }

    std::pair<float, float> frequency =
        convert_number_optional_number(fe, svgtree::AId::BaseFrequency)
            .value_or(std::make_pair(0.0f, 0.0f));

    filtra_types::Turbulence turbulence;
    turbulence.base_frequency_x = frequency.first;
    turbulence.base_frequency_y = frequency.second;
    turbulence.num_octaves = static_cast<int32_t>(std::round(
        attribute_f32(fe, svgtree::AId::NumOctaves).value_or(1.0f)));
    turbulence.seed = attribute_f32(fe, svgtree::AId::Seed).value_or(0.0f);
    turbulence.stitch_tiles = fe.attribute(svgtree::AId::StitchTiles) == "stitch";
    turbulence.kind = kind;

    return FNode::new_(filtra_types::Primitive<Group>{turbulence}, {});
}

// Port of filter.rs convert_subregion.
filtra_types::Subregion convert_subregion(const svgtree::Node& fe, usvg::Units units,
                                          const converter::State& state,
                                          std::optional<NonZeroRect> bbox) {
    filtra_types::Subregion subregion;
    subregion.x = converter::try_convert_length(fe, svgtree::AId::X, units, state);
    subregion.y = converter::try_convert_length(fe, svgtree::AId::Y, units, state);
    subregion.width = converter::try_convert_length(fe, svgtree::AId::Width, units, state);
    subregion.height = converter::try_convert_length(fe, svgtree::AId::Height, units, state);

    if (bbox) {
        if (subregion.x) subregion.x = bbox->x() + *subregion.x * bbox->width();
        if (subregion.y) subregion.y = bbox->y() + *subregion.y * bbox->height();
        if (subregion.width) subregion.width = *subregion.width * bbox->width();
        if (subregion.height) subregion.height = *subregion.height * bbox->height();
    }

    return subregion;
}

// Port of filter.rs find_filter_with_primitives.
svgtree::Node find_filter_with_primitives(const svgtree::Node& node) {
    for (const svgtree::Node& link : node.href_iter()) {
        auto tag = link.tag_name();
        if (!tag || *tag != svgtree::EId::Filter) {
            // "Filter '{}' cannot reference '{}' via 'xlink:href'."
            return svgtree::Node();
        }
        if (link.has_children()) return link;
    }
    return svgtree::Node();
}

// Port of filter.rs collect_children.
FFilter collect_children(const svgtree::Node& filter_node, usvg::Units units,
                         const converter::State& state, std::optional<NonZeroRect> object_bbox,
                         const NonZeroRect& filter_region, converter::Cache& cache) {
    FFilter converted{convert_rect(filter_region)};
    Results results;

    std::optional<NonZeroRect> bbox;
    if (units == usvg::Units::ObjectBoundingBox) {
        // No need to warn. Already checked.
        if (!object_bbox) return converted;
        bbox = object_bbox;
    }

    Size scale = bbox ? bbox->size() : Size::from_wh(1.0f, 1.0f).value();

    for (const svgtree::Node& child : filter_node.children()) {
        auto tag_name = child.tag_name();
        if (!tag_name) continue;

        filtra_types::Subregion subregion = convert_subregion(child, units, state, bbox);

        FNode node;
        bool handled = true;
        switch (*tag_name) {
            case svgtree::EId::FeDropShadow:
                node = convert_drop_shadow(child, scale, results);
                break;
            case svgtree::EId::FeGaussianBlur:
                node = convert_gaussian_blur(child, scale, results);
                break;
            case svgtree::EId::FeOffset:
                node = convert_offset(child, scale, results);
                break;
            case svgtree::EId::FeBlend:
                node = convert_blend(child, results);
                break;
            case svgtree::EId::FeFlood:
                node = FNode::new_(filtra_types::Primitive<Group>{convert_flood(child)}, {});
                break;
            case svgtree::EId::FeComposite:
                node = convert_composite(child, results);
                break;
            case svgtree::EId::FeMerge:
                node = convert_merge(child, results);
                break;
            case svgtree::EId::FeTile:
                node = convert_tile(child, results);
                break;
            case svgtree::EId::FeImage:
                node = convert_image(child, subregion, filter_region, state, cache);
                break;
            case svgtree::EId::FeComponentTransfer:
                node = convert_component_transfer(child, results);
                break;
            case svgtree::EId::FeColorMatrix:
                node = convert_color_matrix(child, results);
                break;
            case svgtree::EId::FeConvolveMatrix:
                node = convert_convolve_matrix(child, results);
                break;
            case svgtree::EId::FeMorphology:
                node = convert_morphology(child, scale, results);
                break;
            case svgtree::EId::FeDisplacementMap:
                node = convert_displacement_map(child, scale, results);
                break;
            case svgtree::EId::FeTurbulence:
                node = convert_turbulence(child);
                break;
            case svgtree::EId::FeDiffuseLighting: {
                auto n = convert_diffuse_lighting(child, results);
                node = n ? *n : transparent_black(child, results);
                break;
            }
            case svgtree::EId::FeSpecularLighting: {
                auto n = convert_specular_lighting(child, results);
                node = n ? *n : transparent_black(child, results);
                break;
            }
            default:
                // "'{}' is not a valid filter primitive. Skipped."
                handled = false;
                break;
        }
        if (!handled) continue;

        node.subregion = subregion;

        // `color-interpolation-filters`, defaulting to `linearRGB`.
        filtra_types::ColorInterpolation color_interpolation =
            filtra_types::ColorInterpolation::LinearRgb;
        if (auto v = child.find_attribute(svgtree::AId::ColorInterpolationFilters)) {
            if (auto ci = parse_color_interpolation(*v)) color_interpolation = *ci;
        }
        node.color_interpolation = color_interpolation;

        converted.push(std::move(node));

        std::optional<std::string> result;
        if (auto r = child.attribute(svgtree::AId::Result)) result = std::string(*r);
        results.push_back(std::move(result));
    }

    return converted;
}

// Port of filter.rs convert_url.
// Returns false for the Rust `Err(())`; on success `out` is the optional filter.
bool convert_url(const svgtree::Node& node, const converter::State& state,
                 std::optional<NonZeroRect> object_bbox, converter::Cache& cache,
                 std::shared_ptr<Filter>& out) {
    out = nullptr;

    usvg::Units units =
        usvg::parser::paint_server::convert_units(node, svgtree::AId::FilterUnits,
                                                  usvg::Units::ObjectBoundingBox);
    usvg::Units primitive_units =
        usvg::parser::paint_server::convert_units(node, svgtree::AId::PrimitiveUnits,
                                                  usvg::Units::UserSpaceOnUse);

    // Check if this element was already converted.
    //
    // Only `userSpaceOnUse` filters can be shared, because `objectBoundingBox`
    // one will be converted into user one and will become node-specific.
    bool cacheable = units == usvg::Units::UserSpaceOnUse &&
                     primitive_units == usvg::Units::UserSpaceOnUse;
    if (cacheable) {
        auto it = cache.filters.find(std::string(node.element_id()));
        if (it != cache.filters.end()) {
            out = it->second;
            return true;
        }
    }

    const svgtypes::Length minus10 = svgtypes::Length::new_(-10.0, svgtypes::LengthUnit::Percent);
    const svgtypes::Length p120 = svgtypes::Length::new_(120.0, svgtypes::LengthUnit::Percent);

    auto rect_opt = NonZeroRect::from_xywh(
        usvg::parser::paint_server::resolve_number(node, svgtree::AId::X, units, state, minus10),
        usvg::parser::paint_server::resolve_number(node, svgtree::AId::Y, units, state, minus10),
        usvg::parser::paint_server::resolve_number(node, svgtree::AId::Width, units, state, p120),
        usvg::parser::paint_server::resolve_number(node, svgtree::AId::Height, units, state, p120));

    if (!rect_opt) {
        // "Filter '{}' has an invalid region. Skipped."
        return false;
    }
    NonZeroRect rect = *rect_opt;

    if (units == usvg::Units::ObjectBoundingBox) {
        if (object_bbox) {
            rect = rect.bbox_transform(*object_bbox);
        } else {
            // "Filters on zero-sized shapes are not allowed."
            return false;
        }
    }

    svgtree::Node node_with_primitives = find_filter_with_primitives(node);
    if (node_with_primitives.is_null()) return false;

    FFilter filter = collect_children(node_with_primitives, primitive_units, state, object_bbox,
                                      rect, cache);
    if (filter.nodes().empty()) return false;

    std::string id_str(node.element_id());
    auto id_opt = NonEmptyString::new_(id_str);
    if (!id_opt) return false;
    NonEmptyString id = *id_opt;

    // Generate ID only when we're parsing `objectBoundingBox` filter for the
    // second time.
    if (!cacheable && cache.filters.count(id.get())) {
        id = cache.gen_filter_id();
        id_str = id.get();
    }

    auto result = std::make_shared<Filter>();
    result->id = id;
    result->filter = std::make_shared<FFilter>(std::move(filter));

    cache.filters[id_str] = result;
    out = result;
    return true;
}

} // namespace

// Port of filter.rs convert.
std::optional<std::vector<std::shared_ptr<Filter>>> convert(
    const svgtree::Node& node, const converter::State& state,
    std::optional<NonZeroRect> object_bbox, converter::Cache& cache) {
    auto value = node.attribute(svgtree::AId::Filter);
    if (!value) return std::vector<std::shared_ptr<Filter>>{};
    // `Filter` has an initial value of `none`, so `attribute::<&str>` yields
    // `None` for it and the list is empty.
    if (*value == "none") return std::vector<std::shared_ptr<Filter>>{};

    bool has_invalid_urls = false;
    std::vector<std::shared_ptr<Filter>> filters;

    svgtypes::FilterValueListParser parser(*value);
    while (auto item = parser.next()) {
        if (!item->is_ok()) {
            // Skip the whole attribute list on error.
            return std::vector<std::shared_ptr<Filter>>{};
        }
        const svgtypes::FilterValue& func = item->unwrap();

        filtra_types::FilterFunction function;

        switch (func.kind) {
            case svgtypes::FilterValue::Kind::Blur:
                function.v = filtra_types::FilterFunction::Blur{
                    usvg::parser::units::convert_user_length(
                        func.blur, node, svgtree::AId::Dx, state)};
                break;
            case svgtypes::FilterValue::Kind::DropShadow: {
                filtra_types::FilterFunction::DropShadow ds;
                ds.dx = usvg::parser::units::convert_user_length(
                    func.drop_shadow.dx, node, svgtree::AId::Dx, state);
                ds.dy = usvg::parser::units::convert_user_length(
                    func.drop_shadow.dy, node, svgtree::AId::Dy, state);
                ds.std_dev = usvg::parser::units::convert_user_length(
                    func.drop_shadow.std_dev, node, svgtree::AId::Dx, state);
                svgtypes::Color color = svgtypes::Color::black();
                if (func.drop_shadow.color) {
                    color = *func.drop_shadow.color;
                } else if (auto c = node.find_attribute(svgtree::AId::Color)) {
                    auto parsed = svgtypes::color_from_str(*c);
                    if (parsed.is_ok()) color = parsed.unwrap();
                }
                ds.color = convert_color(color);
                function.v = ds;
                break;
            }
            case svgtypes::FilterValue::Kind::Brightness:
                function.v = filtra_types::FilterFunction::Brightness{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::Contrast:
                function.v = filtra_types::FilterFunction::Contrast{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::Grayscale:
                function.v = filtra_types::FilterFunction::Grayscale{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::HueRotate:
                function.v = filtra_types::FilterFunction::HueRotate{
                    static_cast<float>(func.angle.to_degrees())};
                break;
            case svgtypes::FilterValue::Kind::Invert:
                function.v = filtra_types::FilterFunction::Invert{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::Opacity:
                function.v = filtra_types::FilterFunction::Opacity{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::Sepia:
                function.v = filtra_types::FilterFunction::Sepia{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::Saturate:
                function.v = filtra_types::FilterFunction::Saturate{
                    static_cast<float>(func.number)};
                break;
            case svgtypes::FilterValue::Kind::Url: {
                svgtree::Node link = node.document()->element_by_id(func.url);
                if (!link.is_null()) {
                    std::shared_ptr<Filter> f;
                    if (convert_url(link, state, object_bbox, cache, f)) {
                        if (f) filters.push_back(f);
                    } else {
                        has_invalid_urls = true;
                    }
                } else {
                    has_invalid_urls = true;
                }
                continue;
            }
        }

        // Filter functions, unlike `filter` elements, do not have a filter region.
        // Instead of the one `from_functions` derives from the content, we currently use a
        // fairly large one. This is far from ideal, but good for now.
        // TODO: Should be fixed eventually.
        NonZeroRect function_region;
        if (std::holds_alternative<filtra_types::FilterFunction::DropShadow>(function.v) ||
            std::holds_alternative<filtra_types::FilterFunction::Blur>(function.v)) {
            function_region = *NonZeroRect::from_xywh(-0.5f, -0.5f, 2.0f, 2.0f);
        } else {
            function_region = *NonZeroRect::from_xywh(-0.1f, -0.1f, 1.2f, 1.2f);
        }

        if (!object_bbox) {
            // "Filter '{}' has an invalid region. Skipped."
            continue;
        }

        NonZeroRect region = function_region.bbox_transform(*object_bbox);
        filtra_types::Rect rect = convert_rect(region);

        FFilter filter = filtra_types::filter_from_functions<Group>({function}, rect);
        filter.region = rect;

        auto f = std::make_shared<Filter>();
        f->id = cache.gen_filter_id();
        f->filter = std::make_shared<FFilter>(std::move(filter));
        filters.push_back(f);
    }

    // If a `filter` attribute had urls pointing to a missing elements and there
    // are no valid filters at all - this is an error.
    //
    // Note that an invalid url is not an error in general.
    if (filters.empty() && has_invalid_urls) {
        return std::nullopt;
    }

    return filters;
}

} // namespace usvg::parser::filter
