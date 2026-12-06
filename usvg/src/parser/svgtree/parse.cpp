// Port of resvg/crates/usvg/src/parser/svgtree/parse.rs
// Port of resvg/crates/usvg/src/parser/svgtree/parse.rs

#include "parser/svgtree/parse.hpp"
#include "parser/svgtree/text.hpp"
#include <algorithm>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
#include <functional>

#include "simplecss/src/lib.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/filter_functions.hpp"
#include "svgtypes/src/paint.hpp"
#include "svgtypes/src/font.hpp"

namespace usvg::svgtree {

// Internal helpers with external linkage (used by svgtree/text.cpp, the port
// of text.rs, which calls super::parse::parse_tag_name / parse_svg_element).
std::optional<EId> parse_tag_name(const roxmltree::Node& node);
uint32_t parse_element_node(const roxmltree::Node& child, const roxmltree::Node& origin,
                            uint32_t parent_id, const simplecss::StyleSheet& css,
                            bool ignore_ids, uint32_t depth, uint32_t max_depth,
                            Document& doc,
                            const std::unordered_map<std::string, roxmltree::Node>& id_map);

// Port of parse.rs parse_tag_name.
std::optional<EId> parse_tag_name(const roxmltree::Node& node) {
    if (!node.is_element()) return std::nullopt;
    auto tn = node.tag_name();
    if (!tn.has_value()) return std::nullopt;
    if (tn->ns_.has_value()) {
        const auto ns = *tn->ns_;
        if (ns != "http://www.w3.org/2000/svg") return std::nullopt;
    }
    return eid_from_str(tn->name());
}

namespace {

// Port of parse.rs DEFAULT_MAX_DEPTH (from parser/options.rs).
inline constexpr uint32_t DEFAULT_MAX_DEPTH = 1024;

struct XmlElementAdapter : simplecss::Element {
    roxmltree::Node node;
    mutable std::unique_ptr<XmlElementAdapter> parent_cache;
    mutable std::unique_ptr<XmlElementAdapter> prev_cache;
    explicit XmlElementAdapter(roxmltree::Node n) : node(n) {}
    const simplecss::Element* parent_element() const override {
        auto p = node.parent_element();
        if (p.is_null()) return nullptr;
        parent_cache = std::make_unique<XmlElementAdapter>(p);
        return parent_cache.get();
    }
    const simplecss::Element* prev_sibling_element() const override {
        auto p = node.prev_sibling_element();
        if (p.is_null()) return nullptr;
        prev_cache = std::make_unique<XmlElementAdapter>(p);
        return prev_cache.get();
    }
    // The node's local tag name must equal `name`.
    bool has_local_name(std::string_view name) const override {
        auto tn = node.tag_name();
        return tn && tn->name() == name;
    }
    bool attribute_matches(std::string_view local,
                           const simplecss::AttributeOperator& op) const override {
        auto v = node.attribute(local);
        if (!v) return false;
        return op.matches(*v);
    }
    // Port of parse.rs `pseudo_class_matches`: only `first-child` is honoured;
    // a static SVG has no link/hover/history state.
    bool pseudo_class_matches(const simplecss::PseudoClass& pc) const override {
        if (pc.kind == simplecss::PseudoClass::Kind::FirstChild) {
            auto p = node.prev_sibling_element();
            return p.is_null();
        }
        return false;
    }
};

std::vector<std::string> style_texts(const roxmltree::Node& parent) {
    std::vector<std::string> out;

    for (auto n = parent.descendants().begin(), e = parent.descendants().end(); n != e; ++n) {
        auto node = *n;
        if (!node.is_element()) continue;
        auto tn = node.tag_name();
        if (!tn || tn->name() != "style") continue;
        // Port of parse.rs style_texts: only `text/css` style elements are used,
        // with `type` absent, empty or `text/css` (ASCII case-insensitive).
        if (auto t = node.attribute("type")) {
            std::string_view type(*t);
            bool ok = type.empty();
            if (!ok && type.size() == 8) {
                ok = true;
                const char* want = "text/css";
                for (size_t i = 0; i < 8; ++i) {
                    char c = type[i];
                    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
                    if (c != want[i]) { ok = false; break; }
                }
            }
            if (!ok) continue;
        }

        std::string text;
        for (auto c = node.first_child(); !c.is_null(); c = c.next_sibling()) {
            if (c.is_text()) text.append(c.text());
        }
        out.push_back(std::move(text));
    }

    return out;
}

simplecss::StyleSheet resolve_css(const std::vector<std::string>& texts,
                                  const std::optional<std::string>& injected_stylesheet) {
    simplecss::StyleSheet sheet;

    // Port of resolve_css: the injected sheet goes first, so an internal
    // `<style>` rule of equal specificity wins by coming later.
    if (injected_stylesheet) {
        sheet.parse_more(*injected_stylesheet);
    }

    for (const std::string& text : texts) {
        sheet.parse_more(text);
    }

    return sheet;
}

// Port of parse.rs resolve_inherit (lines 497-591): an `inherit` value is
// replaced by the value of the nearest ancestor (or the direct parent for
// non-inheritable attributes) that declares the attribute; otherwise it falls
// back to the SVG default value when the attribute has one.
//
// Like Rust, this only pushes into doc.attrs; the caller (parse_element_node)
// assigns the attribute range to the node afterwards, so no range bookkeeping
// is needed here.
//
// Rust walks `doc.get(parent_id).ancestors()`, which is self-inclusive: it
// starts AT parent_id itself (the node being created has not been appended
// yet, so parent_id holds the attributes of the semantic parent element).
bool resolve_inherit(Document& doc, uint32_t parent_id, AId aid) {
    // Port of `has_attribute` (raw attribute presence over the node range,
    // no circular-reference check).
    auto node_has_attribute = [&](uint32_t id) {
        const NodeData& n = doc.node(id);
        if (n.kind != NodeKind::Element) return false;
        for (uint32_t i = n.attributes.start; i < n.attributes.end(); ++i) {
            if (doc.attrs()[i].name == aid) return true;
        }
        return false;
    };

    if (aid_is_inheritable(aid)) {
        // Inheritable attributes can inherit a value from any ancestor.
        // Port of ancestors(): starts at parent_id itself, then follows parent
        // links; stops at the Root node (kind != Element).
        for (uint32_t id = parent_id; id != UINT32_MAX; id = doc.node(id).parent) {
            const NodeData& n = doc.node(id);
            if (n.kind != NodeKind::Element) break;
            if (!node_has_attribute(id)) continue;
            const NodeData& an = doc.node(id);
            for (uint32_t i = an.attributes.start; i < an.attributes.end(); ++i) {
                const auto& a = doc.attrs()[i];
                if (a.name == aid) {
                    doc.attrs_mut().push_back(Attribute{aid, a.value, a.important});
                    return true;
                }
            }
        }
    } else {
        // Non-inheritable attributes can inherit a value only from a direct parent.
        if (node_has_attribute(parent_id)) {
            const NodeData& pn = doc.node(parent_id);
            for (uint32_t i = pn.attributes.start; i < pn.attributes.end(); ++i) {
                const auto& a = doc.attrs()[i];
                if (a.name == aid) {
                    doc.attrs_mut().push_back(Attribute{aid, a.value, a.important});
                    return true;
                }
            }
        }
    }

    // Fallback to a default value if possible (parse.rs lines 541-587).
    std::string_view value;
    switch (aid) {
        case AId::ImageRendering: case AId::ShapeRendering: case AId::TextRendering:
            value = "auto"; break;
        case AId::ClipPath: case AId::Filter: case AId::MarkerEnd: case AId::MarkerMid:
        case AId::MarkerStart: case AId::Mask: case AId::Stroke: case AId::StrokeDasharray:
        case AId::TextDecoration:
            value = "none"; break;
        case AId::FontStretch: case AId::FontStyle: case AId::FontVariant: case AId::FontWeight:
        case AId::LetterSpacing: case AId::WordSpacing:
            value = "normal"; break;
        case AId::Fill: case AId::FloodColor: case AId::StopColor:
            value = "black"; break;
        case AId::FillOpacity: case AId::FloodOpacity: case AId::Opacity: case AId::StopOpacity:
        case AId::StrokeOpacity:
            value = "1"; break;
        case AId::ClipRule: case AId::FillRule:
            value = "nonzero"; break;
        case AId::BaselineShift: value = "baseline"; break;
        case AId::ColorInterpolationFilters: value = "linearRGB"; break;
        case AId::Direction: value = "ltr"; break;
        case AId::Display: value = "inline"; break;
        case AId::FontSize: value = "medium"; break;
        case AId::Overflow: value = "visible"; break;
        case AId::StrokeDashoffset: value = "0"; break;
        case AId::StrokeLinecap: value = "butt"; break;
        case AId::StrokeLinejoin: value = "miter"; break;
        case AId::StrokeMiterlimit: value = "4"; break;
        case AId::StrokeWidth: value = "1"; break;
        case AId::TextAnchor: value = "start"; break;
        case AId::Visibility: value = "visible"; break;
        case AId::WritingMode: value = "lr-tb"; break;
        default:
            return false;
    }

    // Port of Document::append_attribute: a plain push into doc.attrs.
    doc.attrs_mut().push_back(Attribute{aid, roxmltree::StringStorage::Borrowed(value), false});
    return true;
}

// Port of parse.rs append_attribute (lines 467-495): appends (pushes) the
// attribute into doc.attrs, resolving the `inherit` value. Returns false when
// the attribute must be skipped (style/class, tspan href). The node's
// attribute range is assigned by parse_element_node afterwards.
bool append_attribute_full(Document& doc, uint32_t parent_id, EId tag_name, AId aid,
                           roxmltree::StringStorage value, bool important) {
    // The `style` attribute will be split into attributes, so we don't need it.
    // No need to copy a `class` attribute since CSS were already resolved.
    if (aid == AId::Style || aid == AId::Class) return false;

    // Ignore `xlink:href` on `tspan` (which was originally `tref` or `a`),
    // because we will convert `tref` into `tspan` anyway.
    if (tag_name == EId::Tspan && aid == AId::Href) return false;

    if (aid_allows_inherit_value(aid) && value.as_str() == "inherit") {
        return resolve_inherit(doc, parent_id, aid);
    }

    doc.attrs_mut().push_back(Attribute{aid, std::move(value), important});
    return true;
}

// Port of parse.rs write_declaration (lines 404-465): expands the `marker`
// shorthand into marker-start/mid/end, the `font` shorthand into its
// reset + declared properties, and forwards other presentation attributes.
using InsertFn = std::function<void(AId, roxmltree::StringStorage, bool)>;

void write_declaration(const simplecss::Declaration& declaration,
                       const InsertFn& insert) {
    // TODO: perform XML attribute normalization
    bool imp = declaration.important;
    std::string_view val = declaration.value;

    if (declaration.name == "marker") {
        insert(AId::MarkerStart, roxmltree::StringStorage::Owned(std::string(val)), imp);
        insert(AId::MarkerMid, roxmltree::StringStorage::Owned(std::string(val)), imp);
        insert(AId::MarkerEnd, roxmltree::StringStorage::Owned(std::string(val)), imp);
    } else if (declaration.name == "font") {
        auto shorthand = svgtypes::FontShorthand::from_str(val);
        if (shorthand.is_ok()) {
            auto& sh = shorthand.unwrap();
            // First we need to reset all values to their default.
            for (auto [aid, value] : std::initializer_list<std::pair<AId, std::string_view>>{
                {AId::FontStyle, "normal"},
                {AId::FontVariant, "normal"},
                {AId::FontWeight, "normal"},
                {AId::FontStretch, "normal"},
                {AId::LineHeight, "normal"},
                {AId::FontSizeAdjust, "none"},
                {AId::FontKerning, "auto"},
                {AId::FontVariantCaps, "normal"},
                {AId::FontVariantLigatures, "normal"},
                {AId::FontVariantNumeric, "normal"},
                {AId::FontVariantEastAsian, "normal"},
                {AId::FontVariantPosition, "normal"},
            }) {
                insert(aid, roxmltree::StringStorage::Borrowed(value), imp);
            }

            // Then, we set the properties that have been declared.
            if (sh.font_stretch.has_value()) {
                insert(AId::FontStretch, roxmltree::StringStorage::Owned(std::string(*sh.font_stretch)), imp);
            }
            if (sh.font_weight.has_value()) {
                insert(AId::FontWeight, roxmltree::StringStorage::Owned(std::string(*sh.font_weight)), imp);
            }
            if (sh.font_variant.has_value()) {
                insert(AId::FontVariant, roxmltree::StringStorage::Owned(std::string(*sh.font_variant)), imp);
            }
            if (sh.font_style.has_value()) {
                insert(AId::FontStyle, roxmltree::StringStorage::Owned(std::string(*sh.font_style)), imp);
            }
            insert(AId::FontSize, roxmltree::StringStorage::Owned(std::string(sh.font_size)), imp);
            insert(AId::FontFamily, roxmltree::StringStorage::Owned(std::string(sh.font_family)), imp);
        } else {
            // log::warn!("Failed to parse {} value: '{}'", AId::Font, declaration.value);
        }
    } else if (auto aid = aid_from_str(declaration.name)) {
        // Parse only the presentation attributes.
        if (aid_is_presentation(*aid)) {
            insert(*aid, roxmltree::StringStorage::Owned(std::string(val)), imp);
        }
    }
}

// Port of parse.rs write_declarations (lines 394-402) + the `style` attribute
// split (lines 363-377): tokenizes the declaration list and calls
// write_declaration per declaration with the caller's insert closure.
void apply_declarations_via_insert(Document& /*doc*/, std::string_view decl_text,
                                   const InsertFn& insert) {
    simplecss::DeclarationTokenizer dt(decl_text);
    simplecss::Declaration d;
    while (dt.next(d)) {
        write_declaration(d, insert);
    }
}

// Port of parse.rs resolve_href.
// Finds the `href` (unprefixed first, then `xlink:href`) attribute and resolves
// the IRI against the id -> node map.
roxmltree::Node resolve_href(const roxmltree::Node& node,
                             const std::unordered_map<std::string, roxmltree::Node>& id_map) {
    const std::string_view XLINK_NS = "http://www.w3.org/1999/xlink";

    std::optional<std::string_view> link_value;
    bool href_found = false;
    for (auto it = node.attributes().begin(); it != node.attributes().end(); ++it) {
        auto attr = *it;
        if (attr.name() != "href") continue;
        auto ns = attr.namespace_uri();
        if (!ns.has_value()) {
            // Unprefixed `href` takes precedence; stop searching.
            link_value = attr.value();
            href_found = true;
            break;
        }
        if (!href_found && *ns == XLINK_NS) {
            link_value = attr.value();
            href_found = true;
        }
    }
    if (!link_value) return roxmltree::Node{};

    auto iri = svgtypes::IRI::from_str(*link_value);
    if (!iri.is_ok()) return roxmltree::Node{};

    auto it = id_map.find(std::string(iri.unwrap().value));
    if (it == id_map.end()) return roxmltree::Node{};
    return it->second;
}

// Port of parse.rs parse_xml_node_children with use-element href resolution.
void parse_children_depth(Document& doc, uint32_t parent_id, const roxmltree::Node& xml_parent,
                          const simplecss::StyleSheet& css, uint32_t depth,
                          const roxmltree::Node& origin, uint32_t max_depth,
                          const std::unordered_map<std::string, roxmltree::Node>& id_map);

// Port of parse.rs parse_xml_node(link, ..., ignore_ids=true, ...): the linked
// element is parsed as a child of the `use` node.
void parse_linked_element(Document& doc, uint32_t parent_id, const roxmltree::Node& link,
                          const roxmltree::Node& origin, const simplecss::StyleSheet& css,
                          bool ignore_ids, uint32_t depth, uint32_t max_depth,
                          const std::unordered_map<std::string, roxmltree::Node>& id_map);

// Port of parse.rs parse_svg_use_element.
void parse_use_element(Document& doc, uint32_t parent_id, const roxmltree::Node& node,
                       const simplecss::StyleSheet& css, uint32_t depth,
                       const roxmltree::Node& origin, uint32_t max_depth,
                       const std::unordered_map<std::string, roxmltree::Node>& id_map) {
    roxmltree::Node link = resolve_href(node, id_map);
    if (link.is_null()) return;

    if (link == node || link == origin) {
        // log::warn!("Recursive 'use' detected. '{}' will be skipped.", ...);
        return;
    }

    // Make sure we're linked to an SVG element.
    if (!parse_tag_name(link).has_value()) return;

    // Check that none of the linked node's children reference current `use` node
    // via other `use` node.
    //
    // Example:
    // <g id="g1">
    //     <use xlink:href="#use1" id="use2"/>
    // </g>
    // <use xlink:href="#g1" id="use1"/>
    //
    // `use2` should be removed.
    //
    // Also, child should not reference its parent:
    // <g id="g1">
    //     <use xlink:href="#g1" id="use1"/>
    // </g>
    //
    // `use1` should be removed.
    bool is_recursive = false;
    for (auto d = link.descendants().begin(), e = link.descendants().end(); d != e; ++d) {
        auto link_child = *d;
        if (link_child == link) continue; // Rust: descendants().skip(1)
        if (!link_child.is_element()) continue;
        auto tn = link_child.tag_name();
        if (!tn || tn->name() != "use" || (tn->ns_.has_value() && *tn->ns_ != "http://www.w3.org/2000/svg")) {
            continue;
        }
        roxmltree::Node link2 = resolve_href(link_child, id_map);
        if (!link2.is_null() && (link2 == node || link2 == link)) {
            is_recursive = true;
            break;
        }
    }

    if (is_recursive) {
        // log::warn!("Recursive 'use' detected. '{}' will be skipped.", ...);
        return;
    }

    // Port of parse_xml_node(link, node, parent_id, ..., ignore_ids=true, depth+1, ...):
    // parse the linked element as a child of the `use` node with ids ignored.
    parse_linked_element(doc, parent_id, link, node, css, true, depth + 1, max_depth, id_map);
}

void parse_children(Document& doc, uint32_t parent_id, const roxmltree::Node& xml_parent,
                    const simplecss::StyleSheet& css, uint32_t max_depth) {
    std::unordered_map<std::string, roxmltree::Node> id_map;
    for (auto n = xml_parent.descendants().begin(), e = xml_parent.descendants().end(); n != e; ++n) {
        auto node = *n;
        if (!node.is_element()) continue;
        if (auto id = node.attribute("id")) {
            id_map.emplace(std::string(*id), node);
        }
    }
    parse_children_depth(doc, parent_id, xml_parent, css, 0, xml_parent,
                         max_depth, id_map);
}

// Port of parse.rs parse_svg_use_element (forward declaration).
void parse_use_element(Document& doc, uint32_t parent_id, const roxmltree::Node& node,
                       const simplecss::StyleSheet& css, uint32_t depth,
                       const roxmltree::Node& origin, uint32_t max_depth,
                       const std::unordered_map<std::string, roxmltree::Node>& id_map);

// Port of parse.rs parse_xml_node(link, ..., ignore_ids=true, ...): the linked
// element is parsed as a child of the `use` node.
void parse_linked_element(Document& doc, uint32_t parent_id, const roxmltree::Node& link,
                          const roxmltree::Node& origin, const simplecss::StyleSheet& css,
                          bool ignore_ids, uint32_t depth, uint32_t max_depth,
                          const std::unordered_map<std::string, roxmltree::Node>& id_map) {
    uint32_t node_id = parse_element_node(link, origin, parent_id, css, ignore_ids,
                                          depth, max_depth, doc, id_map);
    if (node_id == UINT32_MAX) return;

    auto eid = doc.node(node_id).tag_name;
    if (eid == EId::Use) {
        parse_use_element(doc, node_id, link, css, depth, origin, max_depth, id_map);
    } else if (eid == EId::Text) {
        // Port of parse.rs parse_xml_node's `EId::Text` arm: the linked element
        // is itself a text element, so its content has to go through
        // `parse_svg_text_element` exactly as it would in place.
        parse_svg_text_element(link, node_id, css, doc);
    } else {
        parse_children_depth(doc, node_id, link, css, depth + 1, origin, max_depth, id_map);
    }
}

} // namespace (parse helpers with internal linkage)

// Port of parse.rs parse_svg_element (lines 233-392): parses one XML element
// into the tree. Defined with external linkage: the port of text.rs
// (svgtree/text.cpp) calls super::parse::parse_svg_element.
//
// Rust order of operations (critical for parity):
//   1. attributes are pushed into doc.attrs (via append_attribute /
//      insert_attribute), resolving `inherit` against `parent_id`;
//   2. the node is appended last, capturing the attribute range
//      [attrs_start_idx, doc.attrs.len()).
//
// This means `resolve_inherit(parent_id, ...)` walks the ancestors() of the
// *future parent* (self-inclusive: starts AT parent_id), and the freshly
// pushed attributes always belong to the new node.
uint32_t parse_element_node(const roxmltree::Node& child, const roxmltree::Node& /*origin*/,
                            uint32_t parent_id, const simplecss::StyleSheet& css,
                            bool ignore_ids, uint32_t /*depth*/, uint32_t /*max_depth*/,
                            Document& doc,
                            const std::unordered_map<std::string, roxmltree::Node>& /*id_map*/) {
    auto eid = parse_tag_name(child);
    if (!eid) return UINT32_MAX;

    // TODO: remove?
    // Treat links as groups.
    if (*eid == EId::A) eid = EId::G;

    uint32_t attrs_start_idx = (uint32_t)doc.attrs().size();
    uint32_t href_idx = UINT32_MAX; // port of href_idx: Option<usize>

    // Port of the insert_attribute closure (parse.rs 308-348): appends via
    // append_attribute; if the attribute already exists in the node's range,
    // either replace it in place (new has precedence) or discard the new value
    // (existing !important has precedence), per the CSS important rules.
    auto insert_attribute = [&](AId aid, roxmltree::StringStorage value, bool important) {
        // Check that attribute already exists (relative index within the
        // node's attribute range, like Rust's slice `position`).
        int64_t idx = -1;
        auto& attrs = doc.attrs_mut();
        for (uint32_t i = attrs_start_idx; i < (uint32_t)attrs.size(); ++i) {
            if (attrs[i].name == aid) { idx = (int64_t)(i - attrs_start_idx); break; }
        }

        // Append an attribute as usual.
        bool added = append_attribute_full(doc, parent_id, *eid, aid, value, important);

        // Check that attribute was actually added, because it could be skipped.
        if (added) {
            if (idx >= 0) {
                uint32_t last_idx = (uint32_t)attrs.size() - 1;
                uint32_t existing_idx = attrs_start_idx + (uint32_t)idx;
                // CSS important precedence (see parse.rs 323-337):
                // existing non-important loses to anything -> swap (keep last);
                // existing important wins -> keep existing, drop the new one.
                bool has_precedence = !attrs[existing_idx].important;
                if (has_precedence) {
                    std::swap(attrs[existing_idx], attrs[last_idx]);
                }
                // Remove last.
                attrs.pop_back();
            }
        }
    };

    // Copy presentational attributes first.
    for (auto it = child.attributes().begin(); it != child.attributes().end(); ++it) {
        auto attr = *it;
        std::string_view name = attr.name();
        auto nsuri = attr.namespace_uri();
        // Port of the namespace filter: None | SVG_NS | XLINK_NS | XML_NAMESPACE_NS.
        if (nsuri.has_value() && *nsuri != "http://www.w3.org/2000/svg"
            && *nsuri != "http://www.w3.org/1999/xlink"
            && *nsuri != "http://www.w3.org/XML/1998/namespace") {
            continue;
        }
        auto aid = aid_from_str(name);
        if (!aid) continue;

        // During a `use` resolving, all `id` attributes must be ignored.
        // Otherwise we will get elements with duplicated id's.
        if (ignore_ids && *aid == AId::Id) continue;

        // For some reason those properties are allowed only inside a `style` attribute and CSS.
        if (*aid == AId::MixBlendMode || *aid == AId::Isolation || *aid == AId::FontKerning) {
            continue;
        } else if (*aid == AId::ImageRendering
            && (attr.value() == "smooth" || attr.value() == "high-quality"
                || attr.value() == "crisp-edges" || attr.value() == "pixelated")) {
            continue;
        }

        // SVG 2: when both `href` and `xlink:href` are present, the unprefixed
        // `href` takes precedence and the XLink one must be ignored, regardless
        // of their order in the source document.
        if (*aid == AId::Href) {
            bool is_unprefixed = !nsuri.has_value();
            bool is_xlink = nsuri.has_value() && *nsuri == "http://www.w3.org/1999/xlink";
            if (!is_unprefixed && !is_xlink) continue;

            if (href_idx != UINT32_MAX) {
                // An `href` was already stored. Only an unprefixed `href` is
                // allowed to override it; an `xlink:href` is ignored.
                if (is_unprefixed) {
                    doc.attrs_mut()[href_idx].value = attr.value_storage();
                }
                continue;
            }
        }

        bool added = append_attribute_full(doc, parent_id, *eid, *aid,
                                           attr.value_storage(), false);
        if (added && *aid == AId::Href) {
            href_idx = (uint32_t)doc.attrs().size() - 1;
        }
    }

    // Apply CSS. Rust goes through insert_attribute (dedup + important swap);
    // values are owned copies (StringStorage::new_owned) in Rust.
    XmlElementAdapter adapter(child);
    for (const auto& rule : css.rules) {
        if (rule.selector.matches(adapter)) {
            for (const auto& decl : rule.declarations) {
                write_declaration(decl,
                                  [&](AId aid, roxmltree::StringStorage value, bool important) {
                    insert_attribute(aid, std::move(value), important);
                });
            }
        }
    }

    // Split a `style` attribute (also via insert_attribute; parse.rs 363-377).
    if (auto style = child.attribute("style")) {
        apply_declarations_via_insert(doc, *style, insert_attribute);
    }

    if (doc.nodes().size() > 1000000) {
        // Port of Error::NodesLimitReached: stop parsing further levels.
        return UINT32_MAX;
    }

    // Append the node last, capturing the attribute range (parse.rs 383-389).
    NodeData nd;
    nd.kind = NodeKind::Element;
    nd.tag_name = *eid;
    nd.attributes = ShortRange(attrs_start_idx, (uint32_t)doc.attrs().size() - attrs_start_idx);
    Node n = doc.append(std::move(nd), parent_id);

    return n.id();
}

namespace { // (parse helpers with internal linkage, continued)

void parse_children_depth(Document& doc, uint32_t parent_id, const roxmltree::Node& xml_parent,
                          const simplecss::StyleSheet& css, uint32_t depth,
                          const roxmltree::Node& origin, uint32_t max_depth,
                          const std::unordered_map<std::string, roxmltree::Node>& id_map) {
    if (depth > max_depth) {
        // Port of Error::NodesLimitReached: stop parsing further levels.
        return;
    }
    for (auto child = xml_parent.first_child(); !child.is_null(); child = child.next_sibling()) {
        if (child.is_element()) {
            auto eid0 = parse_tag_name(child);
            if (!eid0) continue;
            if (*eid0 == EId::Style) continue;

            uint32_t node_id = parse_element_node(child, origin, parent_id, css, false,
                                                  depth, max_depth, doc, id_map);
            if (node_id == UINT32_MAX) continue;
            auto eid = doc.node(node_id).tag_name;

            if (eid == EId::Text) {
                // Port of parse.rs parse_xml_node: text elements are handled by
                // svgtree/text.rs (parse_svg_text_element), which appends the
                // trimmed text child nodes itself.
                parse_svg_text_element(child, node_id, css, doc);
            } else if (eid == EId::Use) {
                parse_use_element(doc, node_id, child, css, depth, origin, max_depth, id_map);
            } else {
                parse_children_depth(doc, node_id, child, css, depth + 1, origin,
                                     max_depth, id_map);
            }
        }
        // Rust parse_xml_node: non-element children (text/comments) are simply
        // skipped (parse_tag_name returns None -> Ok(())). Text nodes are only
        // created inside <text> elements by svgtree/text.rs.
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Port of parse.rs find_circular_references / CycleSearch (lines 763-857).
// Detects reference cycles (clip-path, mask, pattern, filter, marker, use)
// that would otherwise make the converter recurse forever. The references
// that close a cycle are recorded in doc.circular_references; attribute
// lookup checks this set and returns None for the closing link, which breaks
// the cycle during conversion exactly like the Rust implementation.

namespace {

// Port of parse.rs `type Reference` + `fn references`.
struct Reference {
    Node user;
    AId aid;
    Node target;
};

// Port of parse.rs is_resource.
bool cycle_is_resource(const Node& node) {
    auto t = node.tag_name();
    if (!t) return false;
    switch (*t) {
        case EId::ClipPath:
        case EId::Mask:
        case EId::Pattern:
        case EId::Filter:
        case EId::Marker:
            return true;
        default:
            return false;
    }
}

// Port of parse.rs push_link: resolves `node`'s attribute `aid` as a link
// and records it when the target has the expected tag name.
Node cycle_node_attribute(const Node& node, AId aid) {
    // Port of svgtree/mod.rs SvgNode::node_attribute (IRI/FuncIRI resolution).
    auto value = node.attribute(aid);
    if (!value) return Node();
    if (aid == AId::Href) {
        auto iri = svgtypes::IRI::from_str(*value);
        if (iri.is_err()) return Node();
        return node.document()->element_by_id(iri.unwrap().value);
    }
    auto iri = svgtypes::FuncIRI::from_str(*value);
    if (iri.is_err()) return Node();
    return node.document()->element_by_id(iri.unwrap().value);
}

void cycle_push_link(const Node& node, AId aid, EId tag_name, std::vector<Reference>& references) {
    Node link = cycle_node_attribute(node, aid);
    if (link.is_null()) return;

    auto t = link.tag_name();
    if (t && *t == tag_name) {
        references.push_back(Reference{node, aid, link});
    }
}

// Port of parse.rs push_references.
void cycle_push_references(const Node& node, std::vector<Reference>& references) {
    if (!node.is_element()) return;

    cycle_push_link(node, AId::ClipPath, EId::ClipPath, references);
    cycle_push_link(node, AId::Mask, EId::Mask, references);

    if (auto value = node.attribute(AId::Filter)) {
        svgtypes::FilterValueListParser parser(*value);
        while (auto item = parser.next()) {
            if (item->is_err()) continue;
            const auto& filter = item->unwrap();
            if (filter.kind != svgtypes::FilterValue::Kind::Url) continue;
            Node link = node.document()->element_by_id(filter.url);
            if (link.is_null()) continue;
            auto t = link.tag_name();
            if (t && *t == EId::Filter) {
                references.push_back(Reference{node, AId::Filter, link});
            }
        }
    }

    // Paint and markers are inherited, so they have to be resolved like during conversion.
    for (AId aid : {AId::Fill, AId::Stroke}) {
        // Port of find_attribute::<&str>: inheritable walk.
        std::optional<std::string_view> value;
        {
            Node n = node;
            while (!n.is_null()) {
                if (auto v = n.attribute(aid)) { value = v; break; }
                n = n.parent_element();
            }
        }
        if (!value) continue;
        auto paint = svgtypes::paint_from_str(*value);
        if (paint.is_err()) continue;
        const auto& p = paint.unwrap();
        if (p.kind != svgtypes::PaintKind::FuncIRI) continue;
        Node link = node.document()->element_by_id(p.iri);
        if (link.is_null()) continue;
        auto t = link.tag_name();
        if (t && *t == EId::Pattern) {
            references.push_back(Reference{node, aid, link});
        }
    }

    // Markers are never drawn inside a clip path.
    auto shape_or = node.tag_name();
    bool is_shape = false;
    if (shape_or) {
        switch (*shape_or) {
            case EId::Rect: case EId::Circle: case EId::Ellipse: case EId::Line:
            case EId::Polyline: case EId::Polygon: case EId::Path:
                is_shape = true;
                break;
            default: break;
        }
    }
    if (is_shape) {
        bool inside_clip_path = false;
        for (const Node& n : node.ancestors()) {
            if (n.has_tag_name(EId::ClipPath)) { inside_clip_path = true; break; }
        }
        if (!inside_clip_path) {
            for (AId aid : {AId::MarkerStart, AId::MarkerMid, AId::MarkerEnd}) {
                // Port of find_attribute::<SvgNode>(aid): marker attributes are
                // inheritable in Rust (not in is_non_inheritable), so the
                // declaring node is searched across all ancestors. E.g. a path
                // inside a marker finds `marker-start` on an ancestor <g>,
                // which closes a cycle back to this marker.
                auto value = node.find_attribute(aid);
                if (!value) continue;
                auto iri = svgtypes::FuncIRI::from_str(*value);
                if (iri.is_err()) continue;
                Node link = node.document()->element_by_id(iri.unwrap().value);
                if (link.is_null()) continue;
                auto t = link.tag_name();
                if (t && *t == EId::Marker) {
                    references.push_back(Reference{node, aid, link});
                }
            }
        }
    }
}

// Port of parse.rs for_each_content_descendant.
template <typename F>
void cycle_for_each_content_descendant(const Node& node, F&& f) {
    for (const Node& child : node.children()) {
        // A `use` stores a copy of the `symbol` it references as its child.
        auto child_tag = child.tag_name();
        bool is_definition = cycle_is_resource(child)
            || (child_tag && *child_tag == EId::Defs)
            || (child_tag && *child_tag == EId::Symbol && !node.has_tag_name(EId::Use));
        if (!is_definition) {
            f(child);
            cycle_for_each_content_descendant(child, f);
        }
    }
}

// Port of parse.rs references(node).
std::vector<Reference> cycle_references(const Node& node) {
    std::vector<Reference> references;
    auto tag = node.tag_name();
    if (tag) {
        switch (*tag) {
            // Masks, filters, paint servers and markers are ignored inside clip paths.
            case EId::ClipPath: {
                cycle_push_link(node, AId::ClipPath, EId::ClipPath, references);
                cycle_for_each_content_descendant(node, [&](const Node& child) {
                    cycle_push_link(child, AId::ClipPath, EId::ClipPath, references);
                });
                break;
            }
            case EId::Mask: {
                cycle_push_link(node, AId::Mask, EId::Mask, references);
                cycle_for_each_content_descendant(node, [&](const Node& child) {
                    cycle_push_references(child, references);
                });
                break;
            }
            case EId::Pattern: {
                cycle_for_each_content_descendant(node, [&](const Node& child) {
                    cycle_push_references(child, references);
                });
                break;
            }
            case EId::Filter: {
                for (const Node& child : node.descendants()) {
                    if (child.has_tag_name(EId::FeImage)) {
                        // Port of node_attribute(AId::Href).
                        auto value = child.attribute(AId::Href);
                        if (!value) continue;
                        auto iri = svgtypes::IRI::from_str(*value);
                        if (iri.is_err()) continue;
                        Node link = child.document()->element_by_id(iri.unwrap().value);
                        if (link.is_null()) continue;
                        auto t = link.tag_name();
                        if (t && (eid_is_graphic(*t) || *t == EId::G || *t == EId::Switch || *t == EId::Svg)) {
                            references.push_back(Reference{child, AId::Href, link});
                        }
                    }
                }
                break;
            }
            case EId::Marker: {
                cycle_for_each_content_descendant(node, [&](const Node& child) {
                    cycle_push_references(child, references);
                });
                break;
            }
            // An element referenced by `feImage`.
            default: {
                cycle_push_references(node, references);
                cycle_for_each_content_descendant(node, [&](const Node& child) {
                    cycle_push_references(child, references);
                });
                break;
            }
        }
    }

    return references;
}

} // namespace

// Port of parse.rs find_circular_references.
std::vector<std::pair<uint32_t, AId>> find_circular_references(Document& doc) {
    // Port of CycleSearch (parse.rs lines 772-857): iterative DFS over
    // resource references; a reference to an InProgress node closes a cycle.
    enum class Visit { InProgress, Done };

    struct CycleSearch {
        std::unordered_map<uint32_t, Visit> visits;
        std::unordered_map<uint32_t, uint32_t> templates;
        std::vector<uint32_t> chain;
        std::vector<std::pair<uint32_t, AId>> circular_references;

        // Port of CycleSearch::with_content: returns the first element in the
        // `xlink:href` chain of a pattern or filter that has children.
        Node with_content(Node node) {
            if (!node.has_tag_name(EId::Pattern) && !node.has_tag_name(EId::Filter)) {
                return node;
            }

            Node current = node;
            Node content;
            while (true) {
                auto it = templates.find(current.id());
                if (it != templates.end()) {
                    content = node.document()->get(it->second);
                    break;
                }

                if (current.has_children()) {
                    content = current;
                    break;
                }

                // Resolves to `node` until the chain is done, which also ends
                // an `xlink:href` cycle.
                templates[current.id()] = node.id();
                chain.push_back(current.id());
                // Port of node_attribute(AId::Href).
                auto value = current.attribute(AId::Href);
                Node link;
                if (value) {
                    auto iri = svgtypes::IRI::from_str(*value);
                    if (iri.is_ok()) {
                        link = current.document()->element_by_id(iri.unwrap().value);
                    }
                }
                auto link_tag = link.is_null() ? std::nullopt : link.tag_name();
                if (!link.is_null() && link_tag && node.tag_name() && *link_tag == *node.tag_name()) {
                    current = link;
                } else {
                    content = node;
                    break;
                }
            }

            for (uint32_t id : chain) {
                templates[id] = content.id();
            }
            chain.clear();

            return content;
        }

        void visit(Node node) {
            node = with_content(node);
            if (visits.count(node.id())) {
                return;
            }

            visits[node.id()] = Visit::InProgress;
            struct Frame {
                uint32_t node_id;
                std::vector<Reference> references;
                size_t pos = 0;
            };
            std::vector<Frame> stack;
            stack.push_back(Frame{node.id(), cycle_references(node), 0});
            while (!stack.empty()) {
                Frame& frame = stack.back();
                if (frame.pos < frame.references.size()) {
                    Reference ref = frame.references[frame.pos++];
                    Node content = with_content(ref.target);
                    auto it = visits.find(content.id());
                    if (it == visits.end()) {
                        visits[content.id()] = Visit::InProgress;
                        stack.push_back(Frame{content.id(), cycle_references(content), 0});
                    } else if (it->second == Visit::InProgress) {
                        // log::warn!("Circular reference to '{}' via '{}' ignored.", ...);
                        circular_references.emplace_back(ref.user.id(), ref.aid);
                    }
                    // Visit::Done: already fully processed, skip.
                } else {
                    visits[frame.node_id] = Visit::Done;
                    stack.pop_back();
                }
            }
        }
    };

    CycleSearch search;
    for (const Node& node : doc.descendants()) {
        if (cycle_is_resource(node)) {
            search.visit(node);
        }
    }

    return search.circular_references;
}

std::optional<Document> parse(roxmltree::Document& xml,
                              const std::optional<std::string>& injected_stylesheet,
                              uint32_t max_depth) {
    Document doc;
    NodeData root;
    root.kind = NodeKind::Root;
    doc.nodes_mut().push_back(std::move(root));

    auto xml_root = xml.root_element();
    if (xml_root.is_null()) return std::nullopt;
    auto svg_eid = parse_tag_name(xml_root);
    if (!svg_eid || *svg_eid != EId::Svg) return std::nullopt;

    // Port of parse.rs style_texts + resolve_css: the injected stylesheet is
    // parsed first so the document's own `<style>` elements take precedence,
    // matching rsvg-convert. Both are parsed into ONE sheet and applied in rule
    // order further down, which is what gives `!important` its precedence over
    // a later, non-important rule.
    const std::vector<std::string> texts = style_texts(xml_root);
    simplecss::StyleSheet css = resolve_css(texts, injected_stylesheet);

    NodeData svg;
    svg.kind = NodeKind::Element;
    svg.tag_name = EId::Svg;
    // Port of parse.rs parse_document_attributes (lines ~1390-1400): the root
    // svg element uses the same parse_svg_element path (via parse_xml_node
    // with parent = Root). Attributes are pushed first, the node is appended
    // last with the captured range.
    uint32_t attrs_start_idx = (uint32_t)doc.attrs().size();
    uint32_t href_idx = UINT32_MAX;

    auto insert_attribute = [&](AId aid, roxmltree::StringStorage value, bool important) {
        int64_t idx = -1;
        auto& attrs = doc.attrs_mut();
        for (uint32_t i = attrs_start_idx; i < (uint32_t)attrs.size(); ++i) {
            if (attrs[i].name == aid) { idx = (int64_t)(i - attrs_start_idx); break; }
        }
        bool added = append_attribute_full(doc, 0, EId::Svg, aid, value, important);
        if (added) {
            if (idx >= 0) {
                uint32_t last_idx = (uint32_t)attrs.size() - 1;
                uint32_t existing_idx = attrs_start_idx + (uint32_t)idx;
                bool has_precedence = !attrs[existing_idx].important;
                if (has_precedence) {
                    std::swap(attrs[existing_idx], attrs[last_idx]);
                }
                attrs.pop_back();
            }
        }
    };

    for (auto it = xml_root.attributes().begin(); it != xml_root.attributes().end(); ++it) {
        auto attr = *it;
        std::string_view name = attr.name();
        auto nsuri = attr.namespace_uri();
        if (nsuri.has_value() && *nsuri != "http://www.w3.org/2000/svg"
            && *nsuri != "http://www.w3.org/1999/xlink"
            && *nsuri != "http://www.w3.org/XML/1998/namespace") {
            continue;
        }
        auto aid = aid_from_str(name);
        if (!aid) continue;

        // For some reason those properties are allowed only inside a `style` attribute and CSS.
        if (*aid == AId::MixBlendMode || *aid == AId::Isolation || *aid == AId::FontKerning) {
            continue;
        } else if (*aid == AId::ImageRendering
            && (attr.value() == "smooth" || attr.value() == "high-quality"
                || attr.value() == "crisp-edges" || attr.value() == "pixelated")) {
            continue;
        }

        // SVG 2 href precedence (same as parse_svg_element).
        if (*aid == AId::Href) {
            bool is_unprefixed = !nsuri.has_value();
            bool is_xlink = nsuri.has_value() && *nsuri == "http://www.w3.org/1999/xlink";
            if (!is_unprefixed && !is_xlink) continue;
            if (href_idx != UINT32_MAX) {
                if (is_unprefixed) {
                    doc.attrs_mut()[href_idx].value = attr.value_storage();
                }
                continue;
            }
        }

        bool added = append_attribute_full(doc, 0, EId::Svg, *aid,
                                           attr.value_storage(), false);
        if (added && *aid == AId::Href) {
            href_idx = (uint32_t)doc.attrs().size() - 1;
        }
    }

    XmlElementAdapter adapter(xml_root);
    for (const auto& rule : css.rules) {
        if (rule.selector.matches(adapter)) {
            for (const auto& decl : rule.declarations) {
                write_declaration(decl,
                                  [&](AId aid, roxmltree::StringStorage value, bool important) {
                    insert_attribute(aid, std::move(value), important);
                });
            }
        }
    }
    if (auto style = xml_root.attribute("style"))
        apply_declarations_via_insert(doc, *style, insert_attribute);

    // Append the root svg node last, capturing the attribute range.
    svg.attributes = ShortRange(attrs_start_idx, (uint32_t)doc.attrs().size() - attrs_start_idx);
    Node svg_node = doc.append(std::move(svg), 0);
    uint32_t svg_id = svg_node.id();

    parse_children(doc, svg_id, xml_root, css, max_depth);

    // Port of parse.rs parse() lines 119-125: the id -> node map is built in
    // one pass after parsing (over the svgtree, not the XML tree).
    doc.links_mut().clear();
    for (const Node& n : doc.descendants()) {
        if (auto id = n.attribute(AId::Id)) {
            doc.links_mut()[std::string(*id)] = n.id();
        }
    }

    doc.circular_references_mut() = find_circular_references(doc);

    return doc;
}

} // namespace usvg::svgtree
