#pragma once

#include <cstdint>
#include <string_view>
#include <optional>
#include <vector>
#include <string>
#include <unordered_map>
#include <span>

#include "names.hpp"
#include "roxmltree/src/lib.hpp"

namespace usvg::svgtree {

struct ShortRange {
    uint32_t start = 0;
    uint32_t len = 0;
    ShortRange() = default;
    ShortRange(uint32_t s, uint32_t l) : start(s), len(l) {}
    uint32_t end() const { return start + len; }
};

struct Attribute {
    AId name = AId::AlignmentBaseline; // TODO: add Unknown sentinel
    roxmltree::StringStorage value;
    bool important = false;
};

enum class NodeKind { Root, Element, Text };

struct NodeData {
    NodeKind kind = NodeKind::Root;
    EId tag_name = EId::Svg;
    ShortRange attributes;
    uint32_t parent = UINT32_MAX;
    uint32_t first_child = UINT32_MAX;
    uint32_t last_child = UINT32_MAX;
    uint32_t prev_sibling = UINT32_MAX;
    uint32_t next_sibling = UINT32_MAX;
    roxmltree::StringStorage text;
};

class Document;
class Node;

class Node {
public:
    Node() = default;
    Node(const Document* doc, uint32_t id) : doc_(doc), id_(id) {}

    bool is_null() const { return doc_ == nullptr; }
    uint32_t id() const { return id_; }
    const Document* document() const { return doc_; }

    bool is_element() const;
    bool is_text() const;
    std::optional<EId> tag_name() const;
    bool has_tag_name(EId eid) const;
    std::string_view element_id() const;

    std::optional<std::string_view> attribute(AId aid) const;
    std::optional<std::string_view> attribute_impl(AId aid) const;
    std::optional<std::string_view> find_attribute(AId aid) const;
    bool has_attribute(AId aid) const;
    std::span<const Attribute> attributes() const;
    std::string_view text() const;

    Node parent() const;
    Node parent_element() const;
    Node prev_sibling() const;
    Node next_sibling() const;
    Node prev_sibling_element() const;
    Node next_sibling_element() const;
    Node first_child() const;
    Node first_element_child() const;
    Node last_child() const;
    Node last_element_child() const;
    bool has_children() const;

    std::vector<Node> children() const;
    std::vector<Node> descendants() const;
    std::vector<Node> ancestors() const;

    // Port of HrefIter: collects the elements linked via `xlink:href`,
    // starting at this node and following `href` links (with cycle detection).
    std::vector<Node> href_iter() const;

    Node find_node_by_id(std::string_view id) const;

    bool operator==(const Node& o) const { return doc_==o.doc_ && id_==o.id_; }
    bool operator!=(const Node& o) const { return !(*this==o); }

private:
    const Document* doc_ = nullptr;
    uint32_t id_ = 0;
    friend class Document;
};

class Descendants {
public:
    Descendants(const Document* doc, uint32_t root) : doc_(doc), root_(root) {}
    struct Iter {
        const Document* doc=nullptr; uint32_t root=0; uint32_t cur=0; bool done=false;
        Node operator*() const;
        Iter& operator++();
        bool operator!=(const Iter& o) const { return done!=o.done || cur!=o.cur; }
        void advance();
    };
    Iter begin() const { return Iter{doc_, root_, root_, false}; }
    Iter end() const { return Iter{doc_, root_, root_, true}; }
private:
    const Document* doc_; uint32_t root_;
};

class Document {
public:
    Document() = default;

    Node root() const { return Node(this, 0); }
    Node root_element() const;
    Descendants descendants() const { return Descendants(this, 0); }
    Node element_by_id(std::string_view id) const;
    Node get(uint32_t id) const { return Node(this, id); }

    const std::vector<NodeData>& nodes() const { return nodes_; }
    const std::vector<Attribute>& attrs() const { return attrs_; }
    std::vector<NodeData>& nodes_mut() { return nodes_; }
    std::vector<Attribute>& attrs_mut() { return attrs_; }
    std::unordered_map<std::string, uint32_t>& links_mut() { return links_; }
    const std::unordered_map<std::string, uint32_t>& links() const { return links_; }

    // Port of svgtree/mod.rs Document::circular_references access.
    std::vector<std::pair<uint32_t, AId>>& circular_references_mut() { return circular_references_; }
    bool has_circular_reference(uint32_t node_id, AId aid) const;

    const NodeData& node(uint32_t id) const { return nodes_[id]; }
    NodeData& node_mut(uint32_t id) { return nodes_[id]; }
    const Attribute& attr(uint32_t id) const { return attrs_[id]; }

    // Mutable access to a Text node's owned string (svgtree/text.rs mutates
    // text nodes in place during trim_text_nodes).
    std::string& text_mut(uint32_t node_id) {
        return *nodes_[node_id].text.owned;
    }

    Node append(NodeData data, uint32_t parent);
    void append_attribute(uint32_t node_id, AId aid, roxmltree::StringStorage value, bool important = false);

    static std::optional<Document> parse(roxmltree::Document& xml,
                                         const std::optional<std::string>& injected_stylesheet,
                                         uint32_t max_depth);

private:
    std::vector<NodeData> nodes_;
    std::vector<Attribute> attrs_;
    std::unordered_map<std::string, uint32_t> links_;
    // Port of svgtree/mod.rs Document::circular_references:
    // Keyed by the element that uses a reference rather than the one that sets
    // it, so that an inherited reference stays valid outside the cycle it closes.
    std::vector<std::pair<uint32_t, AId>> circular_references_;
    friend class Node;
};

} // namespace usvg::svgtree
