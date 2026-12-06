// Port of usvg/src/parser/text.rs
//
// `convert` builds a `Text` node from an SVG `text` element: it resolves the
// per-character positions and rotations, walks the `tspan`/`textPath` children
// into chunks and spans, and finally hands the node to `text::convert` (which
// runs the layout and flattens the glyphs).
#include "parser/text.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <limits>
#include <string_view>

#include "number.hpp"
#include "parser/converter.hpp"
#include "parser/shapes.hpp"
#include "parser/style.hpp"
#include "parser/svgtree/names.hpp"
#include "parser/switch.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/font.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/length.hpp"
#include "svgtypes/src/paint_order.hpp"
#include "text/cache.hpp"
#include "text/layout.hpp"
#include "text/mod.hpp"
#include "tree/text.hpp"

namespace usvg::parser::text {

namespace {

// Port of `str::chars().count()`.
size_t codepoint_count(std::string_view text) {
    size_t count = 0;
    for (size_t i = 0; i < text.size(); ++count) {
        const auto c = static_cast<uint8_t>(text[i]);
        i += c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    }
    return count;
}

// The byte length of a UTF-8 encoded codepoint (`char::len_utf8`).
size_t char_len_utf8(uint32_t c) {
    if (c < 0x80) return 1;
    if (c < 0x800) return 2;
    if (c < 0x10000) return 3;
    return 4;
}

// Port of `value.parse::<svgtypes::Number>()`.
std::optional<double> parse_number(std::string_view value) {
    const auto res = svgtypes::Number::from_str(value);
    if (res.is_err()) return std::nullopt;
    return res.unwrap().value;
}

// Port of `value.parse::<Vec<f32>>()` via `svgtypes::NumberListParser`.
std::optional<std::vector<double>> parse_number_list(std::string_view value) {
    std::vector<double> out;
    svgtypes::NumberListParser parser(value);
    while (auto item = parser.next()) {
        if (item->is_err()) return std::nullopt;
        out.push_back(item->unwrap());
    }
    return out;
}

// Port of converter.rs svg_paint_order_to_usvg.
PaintOrder svg_paint_order_to_usvg(svgtypes::PaintOrder order) {
    if (order.order[0] == svgtypes::PaintOrderKind::Stroke) return PaintOrder::StrokeAndFill;
    if (order.order[0] == svgtypes::PaintOrderKind::Markers &&
        order.order[1] == svgtypes::PaintOrderKind::Stroke) {
        return PaintOrder::StrokeAndFill;
    }
    return PaintOrder::FillAndStroke;
}

// The attribute is parsed with `svgtypes::PaintOrder` and mapped to the
// two-valued usvg order; the default order is `FillAndStroke`.
PaintOrder paint_order_of(const svgtree::Node& node) {
    svgtypes::PaintOrder raw = svgtypes::PaintOrder::from_str("");
    if (auto po = node.find_attribute(svgtree::AId::PaintOrder)) {
        raw = svgtypes::PaintOrder::from_str(*po);
    }
    return svg_paint_order_to_usvg(raw);
}

// Port of `svgtypes::IRI::from_str(href)` -> the referenced node.
svgtree::Node href_node(const svgtree::Node& node) {
    auto value = node.attribute(svgtree::AId::Href);
    if (!value) return svgtree::Node();
    auto iri = svgtypes::IRI::from_str(*value);
    if (iri.is_err()) return svgtree::Node();
    return node.document()->element_by_id(iri.unwrap().value);
}

// Parses a `dominant-baseline` value (`DominantBaseline::default()` is `Auto`).
DominantBaseline parse_dominant_baseline(std::string_view v) {
    if (v == "use-script") return DominantBaseline::UseScript;
    if (v == "no-change") return DominantBaseline::NoChange;
    if (v == "reset-size") return DominantBaseline::ResetSize;
    if (v == "ideographic") return DominantBaseline::Ideographic;
    if (v == "alphabetic") return DominantBaseline::Alphabetic;
    if (v == "hanging") return DominantBaseline::Hanging;
    if (v == "mathematical") return DominantBaseline::Mathematical;
    if (v == "central") return DominantBaseline::Central;
    if (v == "middle") return DominantBaseline::Middle;
    if (v == "text-after-edge") return DominantBaseline::TextAfterEdge;
    if (v == "text-before-edge") return DominantBaseline::TextBeforeEdge;
    return DominantBaseline::Auto;
}

// Parses an `alignment-baseline` value (`AlignmentBaseline::default()` is `Auto`).
AlignmentBaseline parse_alignment_baseline(std::string_view v) {
    if (v == "baseline") return AlignmentBaseline::Baseline;
    if (v == "before-edge") return AlignmentBaseline::BeforeEdge;
    if (v == "text-before-edge") return AlignmentBaseline::TextBeforeEdge;
    if (v == "middle") return AlignmentBaseline::Middle;
    if (v == "central") return AlignmentBaseline::Central;
    if (v == "after-edge") return AlignmentBaseline::AfterEdge;
    if (v == "text-after-edge") return AlignmentBaseline::TextAfterEdge;
    if (v == "ideographic") return AlignmentBaseline::Ideographic;
    if (v == "alphabetic") return AlignmentBaseline::Alphabetic;
    if (v == "hanging") return AlignmentBaseline::Hanging;
    if (v == "mathematical") return AlignmentBaseline::Mathematical;
    return AlignmentBaseline::Auto;
}

bool is_ascii_eq_ignore_case(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char x = a[i];
        char y = b[i];
        if (x >= 'A' && x <= 'Z') x = char(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = char(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

std::string_view trim_view(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

} // namespace

FontStretch conv_font_stretch(const svgtree::Node& node) {
    for (const auto& ancestor : node.ancestors()) {
        if (!ancestor.has_attribute(svgtree::AId::FontStretch)) continue;
        const std::string_view value = ancestor.attribute(svgtree::AId::FontStretch).value_or("");
        if (value == "narrower" || value == "condensed") return FontStretch::Condensed;
        if (value == "ultra-condensed") return FontStretch::UltraCondensed;
        if (value == "extra-condensed") return FontStretch::ExtraCondensed;
        if (value == "semi-condensed") return FontStretch::SemiCondensed;
        if (value == "semi-expanded") return FontStretch::SemiExpanded;
        if (value == "wider" || value == "expanded") return FontStretch::Expanded;
        if (value == "extra-expanded") return FontStretch::ExtraExpanded;
        if (value == "ultra-expanded") return FontStretch::UltraExpanded;
        return FontStretch::Normal;
    }
    return FontStretch::Normal;
}

float resolve_font_weight(const svgtree::Node& node) {
    // `node.ancestors()` is nearest-first; Rust collects, reverses and skips the
    // root, so the port walks from the root downwards.
    std::vector<svgtree::Node> nodes = node.ancestors();
    std::reverse(nodes.begin(), nodes.end());

    float weight = 400.0f;
    for (size_t i = 0; i < nodes.size(); ++i) {
        // Skip the root: it is the first element after reversing, so Rust's
        // `.rev().skip(1)` visits everything except it.
        if (i == 0) continue;
        const std::string_view value = nodes[i].attribute(svgtree::AId::FontWeight).value_or("");
        if (value == "normal") {
            weight = 400.0f;
        } else if (value == "bold") {
            weight = 700.0f;
        } else if (value == "bolder") {
            if (weight < 350.0f) {
                weight = 400.0f;
            } else if (weight < 550.0f) {
                weight = 700.0f;
            } else if (weight < 900.0f) {
                weight = 900.0f;
            }
        } else if (value == "lighter") {
            if (weight < 550.0f) {
                weight = std::min(weight, 100.0f);
            } else if (weight < 750.0f) {
                weight = 400.0f;
            } else {
                weight = 700.0f;
            }
        } else {
            if (const auto number = parse_number(value)) {
                if (*number >= 1.0 && *number <= 1000.0) weight = float(*number);
            }
        }
    }
    return weight;
}

size_t count_chars(const svgtree::Node& node) {
    size_t count = 0;
    for (const auto& child : node.descendants()) {
        if (child.is_text()) count += codepoint_count(child.text());
    }
    return count;
}

std::vector<float> resolve_rotate_list(const svgtree::Node& text_node) {
    std::vector<float> list(count_chars(text_node), 0.0f);
    float last = 0.0f;
    size_t offset = 0;
    for (const auto& child : text_node.descendants()) {
        if (child.is_element()) {
            const auto rotate = child.attribute(svgtree::AId::Rotate);
            if (!rotate) continue;
            const auto values = parse_number_list(*rotate);
            if (!values) continue;
            const size_t child_chars = count_chars(child);
            for (size_t i = 0; i < child_chars && offset + i < list.size(); ++i) {
                if (i < values->size()) {
                    list[offset + i] = float((*values)[i]);
                    last = list[offset + i];
                } else {
                    // A short list repeats its last value.
                    list[offset + i] = last;
                }
            }
        } else if (child.is_text()) {
            offset += codepoint_count(child.text());
        }
    }
    return list;
}

WritingMode convert_writing_mode(const svgtree::Node& text_node) {
    for (const auto& ancestor : text_node.ancestors()) {
        if (!ancestor.has_attribute(svgtree::AId::WritingMode)) continue;
        const std::string_view value =
            ancestor.attribute(svgtree::AId::WritingMode).value_or("lr-tb");
        if (value == "tb" || value == "tb-rl" || value == "vertical-rl" ||
            value == "vertical-lr") {
            return WritingMode::TopToBottom;
        }
        return WritingMode::LeftToRight;
    }
    return WritingMode::LeftToRight;
}

std::vector<CharacterPosition> resolve_positions_list(const svgtree::Node& text_node,
                                                      const converter::State& state) {
    std::vector<CharacterPosition> list(count_chars(text_node));

    size_t offset = 0;
    for (const auto& child : text_node.descendants()) {
        if (child.is_element()) {
            // Positions on `textPath` are ignored.
            if (!child.has_tag_name(svgtree::EId::Text) &&
                !child.has_tag_name(svgtree::EId::Tspan)) {
                continue;
            }

            const size_t child_chars = count_chars(child);

            const auto push_list = [&](svgtree::AId aid,
                                       std::optional<float> CharacterPosition::*field) {
                const auto num_list = units::convert_list(child, aid, state);
                if (!num_list) return;
                // The list is indexed by the *current* tspan's character count.
                const size_t len = std::min(num_list->size(), child_chars);
                for (size_t i = 0; i < len && offset + i < list.size(); ++i) {
                    list[offset + i].*field = (*num_list)[i];
                }
            };

            push_list(svgtree::AId::X, &CharacterPosition::x);
            push_list(svgtree::AId::Y, &CharacterPosition::y);
            push_list(svgtree::AId::Dx, &CharacterPosition::dx);
            push_list(svgtree::AId::Dy, &CharacterPosition::dy);
        } else if (child.is_text()) {
            offset += codepoint_count(child.text());
        }
    }

    return list;
}

std::vector<FontVariation> parse_font_variation_settings(const svgtree::Node& node) {
    std::string_view value;
    bool found = false;
    for (const auto& n : node.ancestors()) {
        if (n.has_attribute(svgtree::AId::FontVariationSettings)) {
            value = n.attribute(svgtree::AId::FontVariationSettings).value_or("");
            found = true;
            break;
        }
    }
    if (!found) return {};

    // "normal" (or an empty value) means no variations.
    if (value.empty() || is_ascii_eq_ignore_case(value, "normal")) return {};

    std::vector<FontVariation> variations;

    size_t pos = 0;
    for (;;) {
        const size_t comma = value.find(',', pos);
        const std::string_view raw_part =
            value.substr(pos, comma == std::string_view::npos ? std::string_view::npos
                                                              : comma - pos);
        const bool last = comma == std::string_view::npos;
        pos = last ? value.size() : comma + 1;

        const std::string_view part = trim_view(raw_part);
        if (!part.empty()) {
            size_t i = 0;
            auto skip_ws = [&] {
                while (i < part.size() && std::isspace(static_cast<unsigned char>(part[i]))) ++i;
            };
            skip_ws();

            if (i < part.size()) {
                const char quote = part[i];
                if (quote == '"' || quote == '\'') {
                    ++i;

                    std::string tag_str;
                    bool closed = false;
                    while (i < part.size()) {
                        const char c = part[i++];
                        if (c == quote) {
                            closed = true;
                            break;
                        }
                        tag_str.push_back(c);
                    }

                    if (closed && tag_str.size() == 4) {
                        skip_ws();

                        const std::string_view value_str = trim_view(part.substr(i));
                        std::optional<float> number;
                        if (const auto parsed = parse_number(value_str)) {
                            number = float(*parsed);
                        } else {
                            // Rust uses `str::parse::<f32>()`, which also
                            // accepts `inf`/`NaN` that the Number parser rejects.
                            std::string buffer(value_str);
                            char* end = nullptr;
                            const float parsed_float = std::strtof(buffer.c_str(), &end);
                            if (end != nullptr && *end == '\0' && !buffer.empty()) {
                                number = parsed_float;
                            }
                        }

                        if (number) {
                            const std::array<uint8_t, 4> tag = {
                                uint8_t(tag_str[0]), uint8_t(tag_str[1]),
                                uint8_t(tag_str[2]), uint8_t(tag_str[3])};
                            variations.push_back(FontVariation::new_(tag, *number));
                        }
                    }
                }
            }
        }

        if (last) break;
    }

    return variations;
}

Font convert_font(const svgtree::Node& node, const converter::State& state) {
    FontStyle style = FontStyle::Normal;
    if (auto v = node.find_attribute(svgtree::AId::FontStyle)) {
        if (*v == "italic") style = FontStyle::Italic;
        else if (*v == "oblique") style = FontStyle::Oblique;
    }

    const FontStretch stretch = conv_font_stretch(node);
    // Rust keeps the unrounded weight for the `wght` axis and rounds it only
    // when storing `Font::weight`.
    const float weight = resolve_font_weight(node);
    std::vector<FontVariation> variations = parse_font_variation_settings(node);

    const auto has_tag = [&](const char* tag) {
        return std::any_of(variations.begin(), variations.end(), [&](const FontVariation& v) {
            return v.tag[0] == uint8_t(tag[0]) && v.tag[1] == uint8_t(tag[1]) &&
                   v.tag[2] == uint8_t(tag[2]) && v.tag[3] == uint8_t(tag[3]);
        });
    };

    // Map the standard font properties to variation axes when not set explicitly.
    if (!has_tag("wght")) {
        variations.push_back(FontVariation::new_({'w', 'g', 'h', 't'}, weight));
    }

    if (!has_tag("wdth")) {
        float wdth = 100.0f;
        switch (stretch) {
            case FontStretch::UltraCondensed: wdth = 50.0f; break;
            case FontStretch::ExtraCondensed: wdth = 62.5f; break;
            case FontStretch::Condensed: wdth = 75.0f; break;
            case FontStretch::SemiCondensed: wdth = 87.5f; break;
            case FontStretch::Normal: wdth = 100.0f; break;
            case FontStretch::SemiExpanded: wdth = 112.5f; break;
            case FontStretch::Expanded: wdth = 125.0f; break;
            case FontStretch::ExtraExpanded: wdth = 150.0f; break;
            case FontStretch::UltraExpanded: wdth = 200.0f; break;
        }
        if (wdth != 100.0f) {
            variations.push_back(FontVariation::new_({'w', 'd', 't', 'h'}, wdth));
        }
    }

    if (!has_tag("ital") && style == FontStyle::Italic) {
        variations.push_back(FontVariation::new_({'i', 't', 'a', 'l'}, 1.0f));
    }

    if (!has_tag("slnt") && style == FontStyle::Oblique) {
        variations.push_back(FontVariation::new_({'s', 'l', 'n', 't'}, -12.0f));
    }

    std::string_view font_families;
    for (const auto& n : node.ancestors()) {
        if (n.has_attribute(svgtree::AId::FontFamily)) {
            font_families = n.attribute(svgtree::AId::FontFamily).value_or("");
            break;
        }
    }

    std::vector<svgtypes::FontFamily> families;
    if (const auto parsed = svgtypes::parse_font_families(font_families); parsed.is_ok()) {
        families = parsed.unwrap();
    }
    if (families.empty()) {
        families.push_back(svgtypes::FontFamily::named(state.opt->font_family));
    }

    Font font;
    font.families = std::move(families);
    font.style = style;
    font.stretch = stretch;
    // Rust: `weight.round() as u16` (`round` is half-away-from-zero).
    font.weight = static_cast<uint16_t>(std::round(weight));
    font.variations = std::move(variations);
    return font;
}

TextDecoration resolve_decoration(const svgtree::Node& tspan, const converter::State& state,
                                 converter::Cache& cache) {
    const auto find_decoration = [](const svgtree::Node& node, std::string_view value) {
        const auto str_value = node.attribute(svgtree::AId::TextDecoration);
        if (!str_value) return false;
        const std::string_view s = *str_value;
        size_t pos = 0;
        while (pos <= s.size()) {
            const size_t sp = s.find(' ', pos);
            const std::string_view token =
                s.substr(pos, sp == std::string_view::npos ? std::string_view::npos : sp - pos);
            if (token == value) return true;
            if (sp == std::string_view::npos) break;
            pos = sp + 1;
        }
        return false;
    };

    const auto gen_style = [&](std::string_view text_decoration)
        -> std::optional<TextDecorationStyle> {
        const auto ancestors = tspan.ancestors();

        const bool any = std::any_of(ancestors.begin(), ancestors.end(),
                                     [&](const svgtree::Node& n) {
                                         return find_decoration(n, text_decoration);
                                     });
        if (!any) return std::nullopt;

        svgtree::Node found;
        for (const auto& n : ancestors) {
            if (find_decoration(n, text_decoration) || n.has_tag_name(svgtree::EId::Text)) {
                found = n;
                break;
            }
        }
        if (found.is_null()) return std::nullopt;

        TextDecorationStyle style;
        style.fill = style::resolve_fill(found, true, state, cache);
        style.stroke = style::resolve_stroke(found, true, state, cache);
        style.paint_order = paint_order_of(found);
        return style;
    };

    TextDecoration decoration;
    decoration.underline = gen_style("underline");
    decoration.overline = gen_style("overline");
    decoration.line_through = gen_style("line-through");
    return decoration;
}

std::vector<BaselineShift> convert_baseline_shift(const svgtree::Node& node,
                                                  const converter::State& state) {
    std::vector<BaselineShift> shift;

    std::vector<svgtree::Node> nodes;
    for (const auto& n : node.ancestors()) {
        if (n.has_tag_name(svgtree::EId::Text)) break;
        nodes.push_back(n);
    }

    for (const auto& n : nodes) {
        const auto attr = n.attribute(svgtree::AId::BaselineShift);
        if (!attr) continue;

        // Rust: `try_attribute::<Length>` first, then a keyword fallback.
        const auto len = svgtypes::length_from_str(*attr);
        if (len.is_ok()) {
            const auto length = len.unwrap();
            float value;
            if (length.unit == svgtypes::LengthUnit::Percent) {
                value = units::resolve_font_size(n, state) * (float(length.number) / 100.0f);
            } else {
                value = units::convert_length(length, n, svgtree::AId::BaselineShift,
                                              Units::ObjectBoundingBox, state);
            }
            shift.push_back(BaselineShift::number_(value));
        } else if (*attr == "sub") {
            shift.push_back(BaselineShift::subscript());
        } else if (*attr == "super") {
            shift.push_back(BaselineShift::superscript());
        } else {
            shift.push_back(BaselineShift::baseline());
        }
    }

    // All-baseline simply means "no shift".
    if (std::all_of(shift.begin(), shift.end(), [](const BaselineShift& b) {
            return b.kind == BaselineShift::Kind::Baseline;
        })) {
        shift.clear();
    }

    return shift;
}

std::optional<TextFlow> resolve_text_flow(const svgtree::Node& node, converter::State& state,
                                          converter::Cache& cache) {
    std::shared_ptr<tiny_skia_path::Path> path;
    std::optional<float> author_length;
    NonEmptyString id;

    bool resolved = false;

    // `path` takes precedence over `href`, unless it yields no path data.
    if (auto path_data = node.attribute(svgtree::AId::Path)) {
        if (auto inline_path = shapes::convert_path_data(*path_data)) {
            // The writer references text paths by ID, so an inline path gets one too.
            id = NonEmptyString::new_(std::string(node.element_id()))
                     .value_or(cache.gen_text_path_id());
            path = std::move(inline_path);
            resolved = true;
        }
    }

    if (!resolved) {
        const svgtree::Node linked_node = href_node(node);
        if (linked_node.is_null()) return std::nullopt;

        auto linked_path = shapes::convert(linked_node, state);
        if (!linked_path) return std::nullopt;

        // The referenced path's own transform has to be applied.
        const auto transform =
            converter::resolve_transform(linked_node, svgtree::AId::Transform, state);
        if (!transform.is_identity()) {
            auto transformed = linked_path->transform(transform);
            if (!transformed) return std::nullopt;
            linked_path = std::make_shared<tiny_skia_path::Path>(std::move(*transformed));
        }

        const auto link_id = NonEmptyString::new_(std::string(linked_node.element_id()));
        if (!link_id) return std::nullopt;
        id = *link_id;
        author_length = shapes::author_path_length(linked_node);
        path = std::move(linked_path);
    }

    float start_offset = 0.0f;
    if (auto start_offset_attr = node.attribute(svgtree::AId::StartOffset)) {
        const auto len = svgtypes::length_from_str(*start_offset_attr);
        if (len.is_ok()) {
            const auto length = len.unwrap();
            if (length.unit == svgtypes::LengthUnit::Percent) {
                // A percentage is a distance along the whole path.
                const double path_len = shapes::path_length(*path);
                start_offset = float(path_len * (length.number / 100.0));
            } else {
                const float offset =
                    style::resolve_length(node, svgtree::AId::StartOffset, state, 0.0f);
                if (author_length && *author_length > 0.0f) {
                    start_offset = float(double(offset) * shapes::path_length(*path) /
                                         double(*author_length));
                } else if (author_length && offset != 0.0f) {
                    // A zero `pathLength` makes any non-zero offset infinite.
                    start_offset = std::copysign(std::numeric_limits<float>::max(), offset);
                } else {
                    start_offset = offset;
                }
            }
        }
    }

    TextPath flow_path;
    flow_path.id = id;
    flow_path.start_offset = start_offset;
    flow_path.path = std::move(path);
    return TextFlow::path_flow(std::make_shared<TextPath>(std::move(flow_path)));
}

namespace {

struct IterState {
    size_t chars_count = 0;
    size_t chunk_bytes_count = 0;
    bool split_chunk = false;
    TextFlow text_flow = TextFlow::linear();
    std::vector<TextChunk> chunks;
};

void collect_text_chunks_impl(const svgtree::Node& parent,
                              const std::vector<CharacterPosition>& pos_list,
                              converter::State& state, converter::Cache& cache,
                              IterState& iter_state) {
    for (const auto& child : parent.children()) {
        if (child.is_element()) {
            if (child.has_tag_name(svgtree::EId::TextPath)) {
                if (!parent.has_tag_name(svgtree::EId::Text)) {
                    // `textPath` is only valid as a direct `text` child.
                    iter_state.chars_count += count_chars(child);
                    continue;
                }

                if (auto flow = resolve_text_flow(child, state, cache)) {
                    iter_state.text_flow = std::move(*flow);
                } else {
                    // Skip an invalid text path and all its children. The chars
                    // count still advances because `pos_list` includes it.
                    iter_state.chars_count += count_chars(child);
                    continue;
                }

                iter_state.split_chunk = true;
            }

            collect_text_chunks_impl(child, pos_list, state, cache, iter_state);

            iter_state.text_flow = TextFlow::linear();

            // The char after a `textPath` starts a new chunk too.
            if (child.has_tag_name(svgtree::EId::TextPath)) {
                iter_state.split_chunk = true;
            }

            continue;
        }

        const std::string_view text = child.text();
        const size_t text_chars = codepoint_count(text);

        if (!converter::is_visible_element(parent, *state.opt)) {
            iter_state.chars_count += text_chars;
            continue;
        }

        TextAnchor anchor = TextAnchor::Start;
        if (auto v = parent.find_attribute(svgtree::AId::TextAnchor)) {
            if (*v == "middle") anchor = TextAnchor::Middle;
            else if (*v == "end") anchor = TextAnchor::End;
        }

        const float font_size_value = units::resolve_font_size(parent, state);
        const auto font_size = tiny_skia_path::NonZeroPositiveF32::new_(font_size_value);
        if (!font_size) {
            // Skip this span.
            iter_state.chars_count += text_chars;
            continue;
        }

        const Font font = convert_font(parent, state);
        const PaintOrder paint_order = paint_order_of(parent);

        DominantBaseline dominant_baseline = DominantBaseline::Auto;
        if (auto v = parent.find_attribute(svgtree::AId::DominantBaseline)) {
            dominant_baseline = parse_dominant_baseline(*v);
        }

        // `no-change` means "use parent".
        if (dominant_baseline == DominantBaseline::NoChange) {
            dominant_baseline = DominantBaseline::Auto;
            const svgtree::Node parent_element = parent.parent_element();
            if (!parent_element.is_null()) {
                if (auto v = parent_element.find_attribute(svgtree::AId::DominantBaseline)) {
                    dominant_baseline = parse_dominant_baseline(*v);
                }
            }
        }

        // Rust: `kerning == 0` or `font-kerning: none` disables kerning.
        bool apply_kerning = true;
        if (style::resolve_length(parent, svgtree::AId::Kerning, state, -1.0f) == 0.0f) {
            apply_kerning = false;
        } else if (parent.find_attribute(svgtree::AId::FontKerning).value_or("") == "none") {
            apply_kerning = false;
        }

        FontOpticalSizing font_optical_sizing = FontOpticalSizing::Auto;
        if (parent.find_attribute(svgtree::AId::FontOpticalSizing).value_or("") == "none") {
            font_optical_sizing = FontOpticalSizing::None;
        }

        std::optional<float> text_length =
            converter::try_convert_length(parent, svgtree::AId::TextLength,
                                          Units::UserSpaceOnUse, state);
        // Negative values are ignored.
        if (text_length && *text_length < 0.0f) text_length = std::nullopt;

        bool visible = true;
        if (auto v = parent.find_attribute(svgtree::AId::Visibility)) {
            visible = *v == "visible";
        }

        TextSpan span;
        span.start = 0;
        span.end = 0;
        span.fill = style::resolve_fill(parent, true, state, cache);
        span.stroke = style::resolve_stroke(parent, true, state, cache);
        span.paint_order = paint_order;
        span.font = font;
        span.font_size = *font_size;
        span.small_caps =
            parent.find_attribute(svgtree::AId::FontVariant).value_or("") == "small-caps";
        span.apply_kerning = apply_kerning;
        span.font_optical_sizing = font_optical_sizing;
        span.decoration = resolve_decoration(parent, state, cache);
        span.visible = visible;
        span.dominant_baseline = dominant_baseline;
        span.alignment_baseline = AlignmentBaseline::Auto;
        if (auto v = parent.find_attribute(svgtree::AId::AlignmentBaseline)) {
            span.alignment_baseline = parse_alignment_baseline(*v);
        }
        span.baseline_shift = convert_baseline_shift(parent, state);
        span.letter_spacing =
            style::resolve_length(parent, svgtree::AId::LetterSpacing, state, 0.0f);
        span.word_spacing = style::resolve_length(parent, svgtree::AId::WordSpacing, state, 0.0f);
        span.text_length = text_length;
        span.length_adjust = LengthAdjust::Spacing;
        if (parent.find_attribute(svgtree::AId::LengthAdjust).value_or("") == "spacingAndGlyphs") {
            span.length_adjust = LengthAdjust::SpacingAndGlyphs;
        }

        bool is_new_span = true;

        // Iterate the codepoints, keeping the byte offsets Rust's `chars()` walk
        // produces: `char_len` drives both the chunk byte counts and `Span::end`.
        size_t byte_pos = 0;
        while (byte_pos < text.size()) {
            const auto c0 = static_cast<uint8_t>(text[byte_pos]);
            const size_t char_len = c0 < 0x80   ? 1
                                    : (c0 >> 5) == 0x6 ? 2
                                    : (c0 >> 4) == 0xE ? 3
                                                       : 4;
            const std::string char_str(text.substr(byte_pos, char_len));
            byte_pos += char_len;

            const size_t idx = iter_state.chars_count;
            const bool has_x = idx < pos_list.size() && pos_list[idx].x.has_value();
            const bool has_y = idx < pos_list.size() && pos_list[idx].y.has_value();

            // A new chunk starts at an absolute position, at the first char of a
            // `textPath`, at the first char after one, or at the very beginning.
            const bool is_new_chunk =
                has_x || has_y || iter_state.split_chunk || iter_state.chunks.empty();

            iter_state.split_chunk = false;

            if (is_new_chunk) {
                iter_state.chunk_bytes_count = 0;

                TextSpan span2 = span;
                span2.start = 0;
                span2.end = char_len;

                TextChunk chunk;
                if (idx < pos_list.size()) {
                    chunk.x = pos_list[idx].x;
                    chunk.y = pos_list[idx].y;
                }
                chunk.anchor = anchor;
                chunk.spans.push_back(std::move(span2));
                chunk.text_flow = iter_state.text_flow;
                chunk.text = char_str;
                iter_state.chunks.push_back(std::move(chunk));
            } else if (is_new_span) {
                TextSpan span2 = span;
                span2.start = iter_state.chunk_bytes_count;
                span2.end = iter_state.chunk_bytes_count + char_len;

                TextChunk& chunk = iter_state.chunks.back();
                chunk.text += char_str;
                chunk.spans.push_back(std::move(span2));
            } else {
                TextChunk& chunk = iter_state.chunks.back();
                chunk.text += char_str;
                if (!chunk.spans.empty()) chunk.spans.back().end += char_len;
            }

            is_new_span = false;
            iter_state.chars_count += 1;
            iter_state.chunk_bytes_count += char_len;
        }
    }
}

std::vector<TextChunk> collect_text_chunks(const svgtree::Node& text_node,
                                           const std::vector<CharacterPosition>& pos_list,
                                           converter::State& state, converter::Cache& cache) {
    IterState iter_state;
    collect_text_chunks_impl(text_node, pos_list, state, cache, iter_state);
    return std::move(iter_state.chunks);
}

} // namespace

void convert(const svgtree::Node& text_node, converter::State& state, converter::Cache& cache,
             Group& parent) {
    const auto pos_list = resolve_positions_list(text_node, state);
    const auto rotate_list = resolve_rotate_list(text_node);
    const WritingMode writing_mode = convert_writing_mode(text_node);

    auto chunks = collect_text_chunks(text_node, pos_list, state, cache);

    // Rust: `find_attribute::<TextRendering>().unwrap_or(state.opt.text_rendering)`,
    // so `auto` and unknown values fall back to the option.
    TextRendering rendering_mode = state.opt->text_rendering;
    if (auto v = text_node.find_attribute(svgtree::AId::TextRendering)) {
        if (*v == "optimizeSpeed") rendering_mode = TextRendering::OptimizeSpeed;
        else if (*v == "optimizeLegibility") rendering_mode = TextRendering::OptimizeLegibility;
        else if (*v == "geometricPrecision") rendering_mode = TextRendering::GeometricPrecision;
    }

    // Nodes generated by markers must not have an ID, otherwise they duplicate.
    std::string id;
    if (!state.inside_marker) id = std::string(text_node.element_id());

    Text text;
    text.id = std::move(id);
    text.rendering_mode = rendering_mode;
    for (const auto& p : pos_list) text.dx.push_back(p.dx.value_or(0.0f));
    for (const auto& p : pos_list) text.dy.push_back(p.dy.value_or(0.0f));
    text.rotate = rotate_list;
    text.writing_mode = writing_mode;
    text.chunks = std::move(chunks);
    text.abs_transform = parent.abs_transform;
    // Everything below is (re)filled by `text::convert`.
    text.bounding_box = tiny_skia_path::Rect{};
    text.abs_bounding_box = tiny_skia_path::Rect{};
    text.stroke_bounding_box = tiny_skia_path::Rect{};
    text.abs_stroke_bounding_box = tiny_skia_path::Rect{};
    text.flattened = std::make_shared<Group>(Group::empty());
    text.layouted = std::make_shared<std::vector<usvg::text::Span>>();

    if (!usvg::text::convert(text, state.opt->font_resolver, *cache.fonts)) return;

    parent.children.push_back(Node{std::make_shared<Text>(std::move(text))});
}

} // namespace usvg::parser::text
