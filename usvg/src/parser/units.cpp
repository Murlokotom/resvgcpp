// Port of resvg/crates/usvg/src/parser/units.rs

#include "parser/units.hpp"

#include <cmath>

#include "tiny-skia-path/src/rect.hpp"

namespace usvg::parser::units {

float convert_percent(float number, float base) {
    return base * number / 100.0f;
}

float convert_length(svgtypes::Length length, const svgtree::Node& node, svgtree::AId aid,
                     usvg::Units object_units, const converter::State& state) {
    const float dpi = state.opt->dpi;
    const float n = static_cast<float>(length.number);
    switch (length.unit) {
        case svgtypes::LengthUnit::None:
        case svgtypes::LengthUnit::Px: return n;
        case svgtypes::LengthUnit::Em: return n * resolve_font_size(node, state);
        case svgtypes::LengthUnit::Ex: return n * resolve_font_size(node, state) / 2.0f;
        case svgtypes::LengthUnit::In: return n * dpi;
        case svgtypes::LengthUnit::Cm: return n * dpi / 2.54f;
        case svgtypes::LengthUnit::Mm: return n * dpi / 25.4f;
        case svgtypes::LengthUnit::Pt: return n * dpi / 72.0f;
        case svgtypes::LengthUnit::Pc: return n * dpi / 6.0f;
        case svgtypes::LengthUnit::Percent: {
            if (object_units == usvg::Units::ObjectBoundingBox) {
                return n / 100.0f;
            }

            const usvg::NonZeroRect& view_box = state.view_box;

            switch (aid) {
                case svgtree::AId::Cx:
                case svgtree::AId::Dx:
                case svgtree::AId::Fx:
                case svgtree::AId::MarkerWidth:
                case svgtree::AId::RefX:
                case svgtree::AId::Rx:
                case svgtree::AId::Width:
                case svgtree::AId::X:
                case svgtree::AId::X1:
                case svgtree::AId::X2:
                    return convert_percent(n, view_box.width());
                case svgtree::AId::Cy:
                case svgtree::AId::Dy:
                case svgtree::AId::Fy:
                case svgtree::AId::Height:
                case svgtree::AId::MarkerHeight:
                case svgtree::AId::RefY:
                case svgtree::AId::Ry:
                case svgtree::AId::Y:
                case svgtree::AId::Y1:
                case svgtree::AId::Y2:
                    return convert_percent(n, view_box.height());
                default: {
                    float vb_len = view_box.width() * view_box.width() + view_box.height() * view_box.height();
                    vb_len = std::sqrt(vb_len / 2.0f);
                    return convert_percent(n, vb_len);
                }
            }
        }
    }
    return n; // unreachable, silences warnings
}

float convert_user_length(svgtypes::Length length, const svgtree::Node& node, svgtree::AId aid,
                          const converter::State& state) {
    return convert_length(std::move(length), node, aid, usvg::Units::UserSpaceOnUse, state);
}

std::optional<std::vector<float>> convert_list(const svgtree::Node& node, svgtree::AId aid,
                                               const converter::State& state) {
    auto text = node.attribute(aid);
    if (!text) return std::nullopt;

    std::vector<float> num_list;
    svgtypes::LengthListParser parser(*text);
    while (auto res = parser.next()) {
        if (res->is_err()) break;
        num_list.push_back(convert_user_length(res->unwrap(), node, aid, state));
    }
    return num_list;
}

float resolve_font_size(const svgtree::Node& node, const converter::State& state) {
    // Collect ancestors, then walk from the top (skip Root) like Rust `iter().rev().skip(1)`.
    std::vector<svgtree::Node> nodes;
    {
        svgtree::Node cur = node;
        while (!cur.is_null()) {
            nodes.push_back(cur);
            cur = cur.parent();
        }
    }

    float font_size = state.opt->font_size;
    const float dpi = state.opt->dpi;
    // nodes is ordered child->root; reverse iteration visits root->child; skip(1) drops the Root,
    // so iteration covers nodes[size-2] .. nodes[0] (the node itself included).
    for (size_t i = nodes.size() - 1; i-- > 0;) {
        const svgtree::Node& n = nodes[i];

        // try_attribute::<Length>(AId::FontSize)
        bool handled = false;
        if (auto fs_attr = n.attribute(svgtree::AId::FontSize)) {
            auto len = svgtypes::length_from_str(*fs_attr);
            if (len.is_ok()) {
                const svgtypes::Length& length = len.unwrap();
                const float num = static_cast<float>(length.number);
                switch (length.unit) {
                    case svgtypes::LengthUnit::None:
                    case svgtypes::LengthUnit::Px: font_size = num; break;
                    case svgtypes::LengthUnit::Em: font_size = num * font_size; break;
                    case svgtypes::LengthUnit::Ex: font_size = num * font_size / 2.0f; break;
                    case svgtypes::LengthUnit::In: font_size = num * dpi; break;
                    case svgtypes::LengthUnit::Cm: font_size = num * dpi / 2.54f; break;
                    case svgtypes::LengthUnit::Mm: font_size = num * dpi / 25.4f; break;
                    case svgtypes::LengthUnit::Pt: font_size = num * dpi / 72.0f; break;
                    case svgtypes::LengthUnit::Pc: font_size = num * dpi / 6.0f; break;
                    case svgtypes::LengthUnit::Percent:
                        // If `font-size` has percent units then its value
                        // is relative to the parent node `font-size`.
                        font_size = num * font_size * 0.01f;
                        break;
                }
                handled = true;
            }
        }
        if (!handled) {
            if (auto name = n.attribute(svgtree::AId::FontSize)) {
                font_size = convert_named_font_size(*name, font_size);
            }
        }
        (void)handled;
    }

    return font_size;
}

float convert_named_font_size(std::string_view name, float parent_font_size) {
    int factor = 0;
    if (name == "xx-small") factor = -3;
    else if (name == "x-small") factor = -2;
    else if (name == "small") factor = -1;
    else if (name == "medium") factor = 0;
    else if (name == "large") factor = 1;
    else if (name == "x-large") factor = 2;
    else if (name == "xx-large") factor = 3;
    else if (name == "smaller") factor = -1;
    else if (name == "larger") factor = 1;
    else factor = 0; // log::warn in Rust

    // 'On a computer screen a scaling factor of 1.2 is suggested between adjacent indexes.'
    return parent_font_size * std::pow(1.2f, static_cast<float>(factor));
}

} // namespace usvg::parser::units
