// Port of roxmltree 0.21.1 src/lib.rs

#include "lib.hpp"

#include <algorithm>

namespace roxmltree {

std::optional<std::string_view> Attribute::namespace_uri() const {
    if (!doc_ || !data_ || !data_->ns_idx.has_value()) return std::nullopt;
    return doc_->ns(*data_->ns_idx).uri();
}

NodeType Node::node_type() const { return doc_ ? data().type : NodeType::Root; }
const NodeData& Node::data() const { return doc_->node(id_); }

std::optional<ExpandedName> Node::tag_name() const {
    if (!doc_) return std::nullopt;
    const auto& d = data();
    if (d.type != NodeType::Element) return std::nullopt;
    ExpandedName n;
    n.name_ = d.tag_name;
    if (d.tag_ns_idx.has_value()) n.ns_ = doc_->ns(*d.tag_ns_idx).uri();
    return n;
}

bool Node::has_tag_name(const ExpandedName& name) const {
    auto tn = tag_name();
    if (!tn.has_value()) return false;
    if (name.ns_.has_value()) return tn->ns_.has_value() && *tn->ns_ == *name.ns_ && tn->name_ == name.name_;
    return tn->name_ == name.name_;
}

bool Node::has_tag_name(std::string_view name) const {
    return has_tag_name(ExpandedName{std::nullopt, name});
}

std::string_view Node::text() const {
    if (!doc_) return {};
    const auto& d = data();
    if (d.type == NodeType::Text || d.type == NodeType::Comment) return d.text.as_str();
    if (d.type == NodeType::PI) return d.pi.value ? *d.pi.value : std::string_view{};
    return {};
}

std::string_view Node::tail() const { return {}; }

std::optional<std::string_view> Node::attribute(std::string_view name) const {
    if (!doc_ || !is_element()) return std::nullopt;
    const auto& d = data();
    for (uint32_t i = d.attr_start; i < d.attr_end; ++i) {
        const auto& a = doc_->attr(i);
        if (a.name == name && !a.ns_idx.has_value()) return a.value.as_str();
    }
    for (uint32_t i = d.attr_start; i < d.attr_end; ++i) {
        const auto& a = doc_->attr(i);
        if (a.name == name) return a.value.as_str();
    }
    return std::nullopt;
}

std::optional<std::string_view> Node::attribute(const ExpandedName& name) const {
    if (!doc_ || !is_element()) return std::nullopt;
    const auto& d = data();
    for (uint32_t i = d.attr_start; i < d.attr_end; ++i) {
        const auto& a = doc_->attr(i);
        std::optional<std::string_view> ans;
        if (a.ns_idx.has_value()) ans = doc_->ns(*a.ns_idx).uri();
        if (a.name == name.name() && ans == name.ns_) return a.value.as_str();
    }
    return std::nullopt;
}

Attribute Node::attribute_node(std::string_view name) const {
    if (!doc_ || !is_element()) return {};
    const auto& d = data();
    for (uint32_t i = d.attr_start; i < d.attr_end; ++i) {
        const auto& a = doc_->attr(i);
        if (a.name == name) return Attribute(doc_, &a);
    }
    return {};
}

bool Node::has_attribute(std::string_view name) const { return attribute(name).has_value(); }
bool Node::has_attribute(const ExpandedName& name) const { return attribute(name).has_value(); }

Attributes Node::attributes() const {
    if (!doc_) return Attributes(nullptr, 0, 0);
    const auto& d = data();
    return Attributes(doc_, d.attr_start, d.attr_end);
}

Namespaces Node::namespaces() const {
    if (!doc_) return Namespaces(nullptr, 0, 0);
    const auto& d = data();
    return Namespaces(doc_, d.ns_start, d.ns_end);
}

Node Node::parent() const {
    if (!doc_) return {};
    const auto& d = data();
    return d.parent == UINT32_MAX ? Node() : Node(doc_, d.parent);
}

Node Node::parent_element() const {
    Node p = parent();
    while (!p.is_null() && !p.is_element()) p = p.parent();
    return p;
}

Node Node::prev_sibling() const {
    if (!doc_) return {};
    const auto& d = data();
    return d.prev_sibling == UINT32_MAX ? Node() : Node(doc_, d.prev_sibling);
}

Node Node::next_sibling() const {
    if (!doc_) return {};
    const auto& d = data();
    return d.next_sibling == UINT32_MAX ? Node() : Node(doc_, d.next_sibling);
}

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

Node Node::first_child() const {
    if (!doc_) return {};
    const auto& d = data();
    return d.first_child == UINT32_MAX ? Node() : Node(doc_, d.first_child);
}

Node Node::last_child() const {
    if (!doc_) return {};
    const auto& d = data();
    return d.last_child == UINT32_MAX ? Node() : Node(doc_, d.last_child);
}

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

Children Node::children() const {
    return Children(doc_, first_child().is_null() ? UINT32_MAX : first_child().id_, UINT32_MAX);
}

Descendants Node::descendants() const { return Descendants(doc_, id_); }

std::string_view Node::document_text() const {
    return doc_ ? doc_->input_text().substr(range_start(), range_end() - range_start()) : std::string_view{};
}

size_t Node::range_start() const { return doc_ ? data().range_start : 0; }
size_t Node::range_end() const { return doc_ ? data().range_end : 0; }

Node Children::Iter::operator*() const { return Node(doc_, cur_); }

Children::Iter& Children::Iter::operator++() {
    if (cur_ != UINT32_MAX) cur_ = doc_->node(cur_).next_sibling;
    return *this;
}

Node Descendants::Iter::operator*() const { return Node(doc_, cur_); }

Descendants::Iter& Descendants::Iter::operator++() {
    advance();
    return *this;
}

void Descendants::Iter::advance() {
    if (done_) return;
    const auto& n = doc_->node(cur_);
    if (n.first_child != UINT32_MAX) {
        cur_ = n.first_child;
        return;
    }
    if (cur_ == root_) {
        done_ = true;
        return;
    }
    uint32_t c = cur_;
    while (true) {
        const auto& cn = doc_->node(c);
        if (cn.next_sibling != UINT32_MAX) {
            cur_ = cn.next_sibling;
            return;
        }
        if (cn.parent == UINT32_MAX || cn.parent == root_) {
            done_ = true;
            cur_ = root_;
            return;
        }
        c = cn.parent;
    }
}

Attribute Attributes::Iter::operator*() const { return Attribute(doc_, &doc_->attr(i_)); }
Namespace Namespaces::Iter::operator*() const { return doc_->ns(i_); }

Node Document::root_element() const {
    for (Node c = root().first_child(); !c.is_null(); c = c.next_sibling()) {
        if (c.is_element()) return c;
    }
    return Node();
}

TextPos Document::text_pos_at(size_t pos) const {
    TextPos p{1, 1};
    const size_t end = std::min(pos, text_.size());
    for (size_t i = 0; i < end; ++i) {
        if (text_[i] == '\n') {
            ++p.row;
            p.col = 1;
        } else {
            ++p.col;
        }
    }
    return p;
}

std::optional<Document> parse_impl(std::string_view text, const ParsingOptions& opt, Error* err);

std::optional<Document> Document::parse(std::string_view text, const ParsingOptions& opt, Error* err) {
    return parse_impl(text, opt, err);
}

} // namespace roxmltree
