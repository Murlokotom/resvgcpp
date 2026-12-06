// Port of usvg/src/parser/svgtree/mod.rs

#include "parser/svgtree/mod.hpp"
#include "parser/svgtree/parse.hpp"

#include <algorithm>
#include <string>

#include "svgtypes/src/funciri.hpp"

namespace usvg::svgtree {

bool Node::is_element() const { return !is_null() && doc_->node(id_).kind == NodeKind::Element; }
bool Node::is_text() const { return !is_null() && doc_->node(id_).kind == NodeKind::Text; }

std::optional<EId> Node::tag_name() const {
    if (!is_element()) return std::nullopt;
    return doc_->node(id_).tag_name;
}

bool Node::has_tag_name(EId eid) const {
    auto t = tag_name();
    return t.has_value() && *t == eid;
}

std::string_view Node::element_id() const {
    auto v = attribute(AId::Id);
    return v ? *v : std::string_view{};
}

// Port of svgtree/mod.rs `is_non_inheritable` (mod.rs 876-896).
static bool is_non_inheritable(AId id) {
    switch (id) {
        case AId::AlignmentBaseline: case AId::BaselineShift: case AId::ClipPath:
        case AId::Display: case AId::Filter: case AId::FloodColor: case AId::FloodOpacity:
        case AId::Mask: case AId::Opacity: case AId::Overflow: case AId::LightingColor:
        case AId::StopColor: case AId::StopOpacity: case AId::TextDecoration:
        case AId::Transform: case AId::TransformOrigin:
            return true;
        default: return false;
    }
}

// Port of svgtree/mod.rs `AId::is_presentation` (mod.rs 738-808).
static bool is_presentation(AId id) {
    switch (id) {
        case AId::AlignmentBaseline: case AId::BaselineShift: case AId::BackgroundColor:
        case AId::ClipPath: case AId::ClipRule: case AId::Color:
        case AId::ColorInterpolation: case AId::ColorInterpolationFilters:
        case AId::ColorRendering: case AId::Direction: case AId::Display:
        case AId::DominantBaseline: case AId::Fill: case AId::FillOpacity:
        case AId::FillRule: case AId::Filter: case AId::FloodColor: case AId::FloodOpacity:
        case AId::FontFamily: case AId::FontKerning: case AId::FontOpticalSizing:
        case AId::FontSize: case AId::FontSizeAdjust: case AId::FontStretch:
        case AId::FontStyle: case AId::FontVariant: case AId::FontWeight:
        case AId::FontVariationSettings: case AId::GlyphOrientationHorizontal:
        case AId::GlyphOrientationVertical: case AId::ImageRendering:
        case AId::Isolation: case AId::LetterSpacing: case AId::LightingColor:
        case AId::MarkerEnd: case AId::MarkerMid: case AId::MarkerStart:
        case AId::Mask: case AId::MaskType: case AId::MixBlendMode:
        case AId::Opacity: case AId::Overflow: case AId::PaintOrder:
        case AId::ShapeRendering: case AId::StopColor: case AId::StopOpacity:
        case AId::Stroke: case AId::StrokeDasharray: case AId::StrokeDashoffset:
        case AId::StrokeLinecap: case AId::StrokeLinejoin: case AId::StrokeMiterlimit:
        case AId::StrokeOpacity: case AId::StrokeWidth: case AId::TextAnchor:
        case AId::TextDecoration: case AId::TextOverflow: case AId::TextRendering:
        case AId::Transform: case AId::TransformOrigin: case AId::UnicodeBidi:
        case AId::VectorEffect: case AId::Visibility: case AId::WhiteSpace:
        case AId::WordSpacing: case AId::WritingMode:
            return true;
        default: return false;
    }
}

// Port of svgtree/mod.rs `AId::is_inheritable` (mod.rs 811-817).
static bool is_inheritable(AId id) {
    if (is_presentation(id)) return !is_non_inheritable(id);
    return false;
}

std::optional<std::string_view> Node::attribute(AId aid) const {
    if (!is_element()) return std::nullopt;
    // Port of svgtree/mod.rs SvgNode::attribute.
    if (doc_->has_circular_reference(id_, aid)) return std::nullopt;
    return attribute_impl(aid);
}

// Port of svgtree/mod.rs `attribute_impl` (mod.rs 290-321): the
// initial-value-of-`none` attributes yield `None` when set to the literal
// `"none"`, which is what makes `marker-end="none"` behave as "unset".
std::optional<std::string_view> Node::attribute_impl(AId aid) const {
    const auto& n = doc_->node(id_);
    std::optional<std::string_view> value;
    for (uint32_t i = n.attributes.start; i < n.attributes.end(); ++i) {
        const auto& a = doc_->attr(i);
        if (a.name == aid) { value = a.value.as_str(); break; }
    }
    if (!value) return std::nullopt;

    switch (aid) {
        case AId::Mask: case AId::MarkerStart: case AId::MarkerMid: case AId::MarkerEnd:
        case AId::ClipPath: case AId::Filter: case AId::FontSizeAdjust:
        case AId::TextDecoration: case AId::Stroke: case AId::StrokeDasharray:
            if (*value == "none") return std::nullopt;
            break;
        default: break;
    }
    return value;
}

// Port of svgtree/mod.rs SvgNode::find_attribute (mod.rs 378-406): walk the
// ancestors for inheritable attributes; for non-inheritable ones only the node
// itself and its direct parent are considered.
std::optional<std::string_view> Node::find_attribute(AId aid) const {
    if (doc_->has_circular_reference(id_, aid)) return std::nullopt;

    if (is_inheritable(aid)) {
        Node n = *this;
        while (!n.is_null()) {
            if (n.has_attribute(aid)) return n.attribute_impl(aid);
            n = n.parent();
        }
        return std::nullopt;
    }

    if (has_attribute(aid)) return attribute_impl(aid);
    // Non-inheritable attributes can inherit a value only from a direct parent.
    Node p = parent_element();
    if (!p.is_null() && p.has_attribute(aid)) return p.attribute_impl(aid);
    return std::nullopt;
}

// Port of svgtree/mod.rs SvgNode::has_attribute: unlike attribute(), this
// inspects the raw attribute list and is NOT affected by circular references
// (resolve_fill relies on this: a self-recursive pattern's `fill` still counts
// as "the attribute is specified", it is only its value that resolves to None).
bool Node::has_attribute(AId aid) const {
    if (!is_element()) return false;
    const auto& n = doc_->node(id_);
    for (uint32_t i = n.attributes.start; i < n.attributes.end(); ++i) {
        if (doc_->attr(i).name == aid) return true;
    }
    return false;
}

bool Document::has_circular_reference(uint32_t node_id, AId aid) const {
    for (const auto& [id, a] : circular_references_) {
        if (id == node_id && a == aid) return true;
    }
    return false;
}

std::span<const Attribute> Node::attributes() const {
    if (!is_element()) return {};
    const auto& n = doc_->node(id_);
    if (n.attributes.len == 0) return {};
    return std::span<const Attribute>(doc_->attrs().data() + n.attributes.start, n.attributes.len);
}

std::string_view Node::text() const {
    if (!is_text()) return {};
    return doc_->node(id_).text.as_str();
}

Node Node::parent() const {
    if (is_null()) return {};
    auto p = doc_->node(id_).parent;
    return p == UINT32_MAX ? Node() : Node(doc_, p);
}

Node Node::parent_element() const {
    Node p = parent();
    while (!p.is_null() && !p.is_element()) p = p.parent();
    return p.is_element() ? p : Node();
}

Node Node::prev_sibling() const { auto v = doc_->node(id_).prev_sibling; return v==UINT32_MAX?Node():Node(doc_,v); }
Node Node::next_sibling() const { auto v = doc_->node(id_).next_sibling; return v==UINT32_MAX?Node():Node(doc_,v); }

Node Node::prev_sibling_element() const {
    Node n = prev_sibling();
    while (!n.is_null() && !n.is_element()) n = n.prev_sibling();
    return n;
}

Node Node::next_sibling_element() const {
    Node n = next_sibling();
    while (!n.is_null() && !n.is_element()) n = n.next_sibling();
    return n;
}

Node Node::first_child() const { auto v = doc_->node(id_).first_child; return v==UINT32_MAX?Node():Node(doc_,v); }
Node Node::last_child() const { auto v = doc_->node(id_).last_child; return v==UINT32_MAX?Node():Node(doc_,v); }

Node Node::first_element_child() const {
    Node n = first_child();
    while (!n.is_null() && !n.is_element()) n = n.next_sibling();
    return n;
}

Node Node::last_element_child() const {
    Node n = last_child();
    while (!n.is_null() && !n.is_element()) n = n.prev_sibling();
    return n;
}

bool Node::has_children() const { return !first_child().is_null(); }

std::vector<Node> Node::children() const {
    std::vector<Node> out;
    for (Node n = first_child(); !n.is_null(); n = n.next_sibling()) out.push_back(n);
    return out;
}

std::vector<Node> Node::descendants() const {
    std::vector<Node> out;
    for (auto it = Descendants(doc_, id_).begin(), end = Descendants(doc_, id_).end(); it != end; ++it) out.push_back(*it);
    return out;
}

std::vector<Node> Node::ancestors() const {
    // Port of svgtree/mod.rs Ancestors: starts at this node, then parents.
    std::vector<Node> out;
    for (Node n = *this; !n.is_null(); n = n.parent()) out.push_back(n);
    return out;
}

Node Node::find_node_by_id(std::string_view idv) const {
    return doc_->element_by_id(idv);
}

// Port of svgtree/mod.rs SvgNode::node_attribute(AId::Href).
static Node node_href_attribute(const Node& node) {
    auto value = node.attribute(AId::Href);
    if (!value) return Node();

    // svgtypes::IRI::from_str(value).ok().map(|v| v.0)
    auto iri = svgtypes::IRI::from_str(*value);
    if (iri.is_err()) return Node();
    return node.document()->element_by_id(iri.unwrap().value);
}

// Port of svgtree/mod.rs HrefIter (eager collection; the Rust iterator is
// consumed wholesale by every caller, so a vector keeps the C++ API simple).
std::vector<Node> Node::href_iter() const {
    std::vector<Node> out;
    if (is_null()) return out;

    uint32_t origin = id_;
    uint32_t curr = origin;
    bool is_first = true;
    bool is_finished = false;
    std::vector<uint32_t> visited; // VisitedLinks

    while (!is_finished) {
        if (is_first) {
            is_first = false;
            out.push_back(doc_->get(curr));
            continue;
        }

        Node link = node_href_attribute(doc_->get(curr));
        if (!link.is_null()) {
            // VisitedLinks::insert: returns false if already visited.
            bool already = false;
            for (uint32_t v : visited) {
                if (v == link.id()) { already = true; break; }
            }
            if (already) {
                // circular 'xlink:href' reference
                is_finished = true;
                break;
            }
            visited.push_back(link.id());

            curr = link.id();
            out.push_back(link);
        } else {
            break;
        }
    }
    return out;
}

Node Descendants::Iter::operator*() const { return Node(doc, cur); }
Descendants::Iter& Descendants::Iter::operator++() { advance(); return *this; }
void Descendants::Iter::advance() {
    if (done) return;
    const auto& n = doc->node(cur);
    if (n.first_child != UINT32_MAX) { cur = n.first_child; return; }
    if (cur == root) { done = true; return; }
    uint32_t c = cur;
    while (true) {
        const auto& cn = doc->node(c);
        if (cn.next_sibling != UINT32_MAX) { cur = cn.next_sibling; return; }
        if (cn.parent == UINT32_MAX || cn.parent == root) { done = true; cur = root; return; }
        c = cn.parent;
    }
}

Node Document::root_element() const {
    for (Node c = root().first_child(); !c.is_null(); c = c.next_sibling()) if (c.is_element()) return c;
    return Node();
}

Node Document::element_by_id(std::string_view idv) const {
    auto it = links_.find(std::string(idv));
    if (it == links_.end()) return Node();
    return Node(this, it->second);
}

Node Document::append(NodeData data, uint32_t parent) {
    uint32_t id = (uint32_t)nodes_.size();
    data.parent = parent;
    nodes_.push_back(std::move(data));
    auto& p = nodes_[parent];
    if (p.first_child == UINT32_MAX) p.first_child = id;
    if (p.last_child != UINT32_MAX) {
        nodes_[p.last_child].next_sibling = id;
        nodes_[id].prev_sibling = p.last_child;
    }
    p.last_child = id;
    return Node(this, id);
}

void Document::append_attribute(uint32_t node_id, AId aid, roxmltree::StringStorage value, bool important) {
    auto& n = nodes_[node_id];
    if (n.attributes.len == 0) {
        n.attributes.start = (uint32_t)attrs_.size();
    }
    // Legacy helper: kept for compatibility; does not implement the Rust
    // parse.rs attribute-range model (attrs are pushed before the node is
    // appended). Parser code must use the push-model helpers in parse.cpp.
    attrs_.push_back(Attribute{aid, std::move(value), important});
    n.attributes.len += 1;
}

std::optional<Document> Document::parse(roxmltree::Document& xml,
                                       const std::optional<std::string>& injected_stylesheet,
                                       uint32_t max_depth) {
    return ::usvg::svgtree::parse(xml, injected_stylesheet, max_depth);
}

} // namespace usvg::svgtree
