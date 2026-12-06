// Port of resvg/crates/usvg/src/parser/svgtree/text.rs

#include "parser/svgtree/text.hpp"

#include <string>

#include "parser/svgtree/parse.hpp"
#include "svgtypes/src/funciri.hpp"

namespace usvg::svgtree {

// Forward declarations from parse.cpp (defined in parse.cpp's anonymous
// namespace; internal linkage is fine because both TUs are in the same
// usvg::svgtree namespace and the definitions use the same mangled
// signatures... actually anonymous namespace members have internal linkage,
// so cross-TU references need the declarations to live OUTSIDE the anonymous
// namespace here in text.cpp, matching by qualified name is impossible.
// The functions are therefore declared in parse.hpp as internal helpers.
std::optional<EId> parse_tag_name(const roxmltree::Node& node);
uint32_t parse_element_node(const roxmltree::Node& child, const roxmltree::Node& origin,
                            uint32_t parent_id, const simplecss::StyleSheet& css,
                            bool ignore_ids, uint32_t depth, uint32_t max_depth,
                            Document& doc,
                            const std::unordered_map<std::string, roxmltree::Node>& id_map);

enum class XmlSpace { Default, Preserve };

// Port of text.rs get_xmlspace: reads the node's xml:space attribute.
// `attribute` performs the circular-reference check like the Rust SvgNode
// method used in the baseline.
XmlSpace get_xmlspace(const Document& doc, uint32_t node_id, XmlSpace def) {
    Node n(const_cast<Document*>(&doc), node_id);
    auto v = n.attribute(AId::Space);
    if (!v.has_value()) return def;
    if (*v == "preserve") return XmlSpace::Preserve;
    return XmlSpace::Default;
}

// Port of text.rs trim_text.
std::string trim_text(std::string_view text, XmlSpace space) {
    std::string s;
    s.reserve(text.size());

    char prev = '0';
    for (char c : text) {
        // \r, \n and \t should be converted into spaces.
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';

        // Skip continuous spaces.
        if (space == XmlSpace::Default && c == ' ' && c == prev) continue;

        prev = c;
        s.push_back(c);
    }

    return s;
}

// Port of text.rs collect_text_nodes.
void collect_text_nodes(const Document& doc, uint32_t parent_id, size_t depth,
                        std::vector<std::pair<uint32_t, size_t>>& nodes) {
    Node parent(const_cast<Document*>(&doc), parent_id);
    for (Node child = parent.first_child(); !child.is_null(); child = child.next_sibling()) {
        if (child.is_text()) {
            nodes.emplace_back(child.id(), depth);
        } else if (child.is_element()) {
            collect_text_nodes(doc, child.id(), depth + 1, nodes);
        }
    }
}

// Direct mutable access to a text node's text (text nodes have no attributes).
std::string& node_text_mut(Document& doc, uint32_t node_id) {
    return doc.text_mut(node_id);
}

// Port of text.rs trim_text_nodes.
void trim_text_nodes(Document& doc, uint32_t text_elem_id, XmlSpace xmlspace) {
    std::vector<std::pair<uint32_t, size_t>> nodes;
    collect_text_nodes(doc, text_elem_id, 0, nodes);

    // `trim` has already collapsed all spaces into a single one,
    // so we have to check only for one leading or trailing space.

    if (nodes.size() == 1) {
        // Process element with a single text node child.
        uint32_t node_id = nodes[0].first;

        if (xmlspace == XmlSpace::Default) {
            std::string& text = node_text_mut(doc, node_id);
            switch (text.size()) {
            case 0: break; // An empty string. Do nothing.
            case 1:
                // If string has only one character and it's a space - clear this string.
                if (text[0] == ' ') text.clear();
                break;
            default:
                // 'text' has at least 2 bytes, so indexing is safe.
                if (text.front() == ' ') text.erase(text.begin());
                if (text.back() == ' ') text.pop_back();
                break;
            }
        }
        // Do nothing when xml:space=preserve.
    } else if (nodes.size() > 1) {
        // Process element with many text node children.

        // We manage all text nodes as a single text node and try to remove
        // duplicated spaces across nodes.
        size_t i = 0;
        size_t len = nodes.size() - 1;
        uint32_t last_non_empty = UINT32_MAX;
        while (i < len) {
            // Process pairs.
            uint32_t node1_id = nodes[i].first;
            size_t depth1 = nodes[i].second;
            uint32_t node2_id = nodes[i + 1].first;
            size_t depth2 = nodes[i + 1].second;

            if (Node(const_cast<Document*>(&doc), node1_id).text().empty()) {
                if (last_non_empty != UINT32_MAX) node1_id = last_non_empty;
            }

            // Parent of the text node is always an element node and always exists.
            uint32_t p1 = doc.node(node1_id).parent;
            uint32_t p2 = doc.node(node2_id).parent;
            XmlSpace xmlspace1 = get_xmlspace(doc, p1, xmlspace);
            XmlSpace xmlspace2 = get_xmlspace(doc, p2, xmlspace);

            // >text<..>text<
            //  1  2    3  4
            std::string_view text1 = Node(const_cast<Document*>(&doc), node1_id).text();
            std::string_view text2 = Node(const_cast<Document*>(&doc), node2_id).text();
            // NOTE: StringStorage views are stable here (doc is not mutated
            // between the reads and the writes below).
            std::optional<uint8_t> c1 = !text1.empty() ? std::optional<uint8_t>((uint8_t)text1.front()) : std::nullopt;
            std::optional<uint8_t> c2 = !text1.empty() ? std::optional<uint8_t>((uint8_t)text1.back()) : std::nullopt;
            std::optional<uint8_t> c3 = !text2.empty() ? std::optional<uint8_t>((uint8_t)text2.front()) : std::nullopt;
            std::optional<uint8_t> c4 = !text2.empty() ? std::optional<uint8_t>((uint8_t)text2.back()) : std::nullopt;

            // NOTE: xml:space processing is mostly an undefined behavior,
            // because everyone does it differently.
            // We're mimicking the Chrome behavior.

            if (depth1 < depth2) {
                if (c3 == std::optional<uint8_t>(' ')) {
                    if (xmlspace2 == XmlSpace::Default) {
                        std::string& t = node_text_mut(doc, node2_id);
                        if (!t.empty() && t.front() == ' ') t.erase(t.begin());
                    }
                }
            } else {
                if (c2 == std::optional<uint8_t>(' ') && c2 == c3) {
                    if (xmlspace1 == XmlSpace::Default && xmlspace2 == XmlSpace::Default) {
                        std::string& t = node_text_mut(doc, node1_id);
                        if (!t.empty() && t.back() == ' ') t.pop_back();
                    } else {
                        if (xmlspace1 == XmlSpace::Preserve && xmlspace2 == XmlSpace::Default) {
                            std::string& t = node_text_mut(doc, node2_id);
                            if (!t.empty() && t.front() == ' ') t.erase(t.begin());
                        }
                    }
                }
            }

            bool is_first = i == 0;
            bool is_last = i == len - 1;

            text1 = Node(const_cast<Document*>(&doc), node1_id).text();
            text2 = Node(const_cast<Document*>(&doc), node2_id).text();

            if (is_first && c1 == std::optional<uint8_t>(' ')
                && xmlspace1 == XmlSpace::Default && !text1.empty()) {
                // Remove a leading space from a first text node.
                std::string& t = node_text_mut(doc, node1_id);
                if (!t.empty() && t.front() == ' ') t.erase(t.begin());
            } else if (is_last && c4 == std::optional<uint8_t>(' ')
                && !text2.empty() && xmlspace2 == XmlSpace::Default) {
                // Remove a trailing space from a last text node.
                // Also check that 'text2' is not empty already.
                std::string& t = node_text_mut(doc, node2_id);
                if (!t.empty() && t.back() == ' ') t.pop_back();
            }

            text1 = Node(const_cast<Document*>(&doc), node1_id).text();
            text2 = Node(const_cast<Document*>(&doc), node2_id).text();

            if (is_last && c2 == std::optional<uint8_t>(' ')
                && !text1.empty() && text2.empty()
                && (!text1.empty() && text1.back() == ' ')) {
                std::string& t = node_text_mut(doc, node1_id);
                if (!t.empty() && t.back() == ' ') t.pop_back();
            }

            text1 = Node(const_cast<Document*>(&doc), node1_id).text();
            if (!std::string_view(text1).empty()) {
                // Port of text.trim().is_empty() check.
                bool only_spaces = true;
                for (char ch : text1) {
                    if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') { only_spaces = false; break; }
                }
                if (!only_spaces) last_non_empty = node1_id;
            }

            i += 1;
        }
    }

    // TODO: find a way to remove all empty text nodes
}

// Port of text.rs resolve_tref_text.
std::optional<std::string> resolve_tref_text(const roxmltree::Document& xml,
                                             const std::string_view href) {
    auto iri = svgtypes::IRI::from_str(href);
    if (iri.is_err()) return std::nullopt;
    std::string_view id = iri.unwrap().value;

    // Find linked element in the original tree.
    roxmltree::Node found;
    for (auto it = xml.descendants().begin(), e = xml.descendants().end(); it != e; ++it) {
        auto n = *it;
        if (auto v = n.attribute("id"); v.has_value() && *v == id) { found = n; break; }
    }
    if (found.is_null()) return std::nullopt;

    // `tref` should be linked to an SVG element.
    if (!parse_tag_name(found).has_value()) return std::nullopt;

    // 'All character data within the referenced element, including character
    // data enclosed within additional markup, will be rendered.'
    //
    // So we don't care about attributes and everything. Just collecting text
    // nodes data. Filter by `is_text()` first since `text()` looks up text
    // nodes in element children and would produce duplicates.
    std::string text;
    for (auto it = found.descendants().begin(), e = found.descendants().end(); it != e; ++it) {
        auto n = *it;
        if (!n.is_text()) continue;
        text.append(n.text());
    }
    if (text.empty()) return std::nullopt;
    return text;
}

// Port of text.rs parse_svg_text_element_impl.
void parse_svg_text_element_impl(const roxmltree::Node& parent, uint32_t parent_id,
                                 const simplecss::StyleSheet& style_sheet, XmlSpace space,
                                 Document& doc) {
    for (roxmltree::Node node = parent.first_child(); !node.is_null(); node = node.next_sibling()) {
        if (node.is_text()) {
            std::string text = trim_text(node.text(), space);
            // Port of Document::append(parent_id, NodeKind::Text(text)): text
            // nodes own their string.
            NodeData nd;
            nd.kind = NodeKind::Text;
            nd.text = roxmltree::StringStorage::Owned(std::move(text));
            doc.append(std::move(nd), parent_id);
            continue;
        }

        auto tag_name = parse_tag_name(node);
        if (!tag_name.has_value()) continue;

        if (*tag_name == EId::A) {
            // Treat links as simple text.
            tag_name = EId::Tspan;
        }

        if (!(*tag_name == EId::Tspan || *tag_name == EId::Tref || *tag_name == EId::TextPath)) {
            continue;
        }

        // `textPath` must be a direct `text` child.
        auto parent_tn = parent.tag_name();
        if (*tag_name == EId::TextPath && (!parent_tn.has_value() || parent_tn->name() != "text")) {
            continue;
        }

        // We are converting `tref` into `tspan` to simplify later use.
        bool is_tref = false;
        if (*tag_name == EId::Tref) {
            tag_name = EId::Tspan;
            is_tref = true;
        }

        // Port of super::parse::parse_svg_element: build the element the same
        // way parse_element_node does (attrs first, node last). We reuse the
        // full parse path but override the tag name (A -> Tspan, Tref ->
        // Tspan) by temporarily wrapping... the simplest correct approach:
        // call parse_element_node and then patch its tag name.
        uint32_t node_id = parse_element_node(node, roxmltree::Node(), parent_id,
                                              style_sheet, false, 0, 0, doc, {});
        if (node_id == UINT32_MAX) continue;
        doc.node_mut(node_id).tag_name = *tag_name;

        XmlSpace space2 = get_xmlspace(doc, node_id, space);

        if (is_tref) {
            // Port of node.attribute((XLINK_NS, "href")).or_else(|| node.attribute("href")).
            std::optional<std::string_view> link_value;
            for (auto it = node.attributes().begin(); it != node.attributes().end(); ++it) {
                auto attr = *it;
                if (attr.name() == "href" && attr.namespace_uri().has_value()
                    && *attr.namespace_uri() == "http://www.w3.org/1999/xlink") {
                    link_value = attr.value();
                    break;
                }
            }
            if (!link_value.has_value()) {
                for (auto it = node.attributes().begin(); it != node.attributes().end(); ++it) {
                    auto attr = *it;
                    if (attr.name() == "href") { link_value = attr.value(); break; }
                }
            }

            if (link_value.has_value()) {
                auto text = resolve_tref_text(node.document(), *link_value);
                if (text.has_value()) {
                    std::string trimmed = trim_text(*text, space2);
                    NodeData nd;
                    nd.kind = NodeKind::Text;
                    nd.text = roxmltree::StringStorage::Owned(std::move(trimmed));
                    doc.append(std::move(nd), node_id);
                }
            }
        } else {
            parse_svg_text_element_impl(node, node_id, style_sheet, space2, doc);
        }
    }
}

// Port of text.rs parse_svg_text_element.
void parse_svg_text_element(const roxmltree::Node& parent, uint32_t parent_id,
                            const simplecss::StyleSheet& style_sheet, Document& doc) {
    // debug_assert_eq!(parent.tag_name().name(), "text");

    XmlSpace space;
    if (Node(const_cast<Document*>(&doc), parent_id).has_attribute(AId::Space)) {
        space = get_xmlspace(doc, parent_id, XmlSpace::Default);
    } else {
        // Port of ancestors().find(|n| n.has_attribute(AId::Space)): ancestors()
        // is self-inclusive in Rust, but this branch runs only when the node
        // itself has no xml:space, so starting from the parent matches.
        space = XmlSpace::Default;
        for (uint32_t id = doc.node(parent_id).parent; id != UINT32_MAX; id = doc.node(id).parent) {
            Node n(const_cast<Document*>(&doc), id);
            if (n.has_attribute(AId::Space)) {
                space = get_xmlspace(doc, id, XmlSpace::Default);
                break;
            }
        }
    }

    parse_svg_text_element_impl(parent, parent_id, style_sheet, space, doc);

    trim_text_nodes(doc, parent_id, space);
}

} // namespace usvg::svgtree
