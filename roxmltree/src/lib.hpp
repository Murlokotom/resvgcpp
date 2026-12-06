// Port of roxmltree/src/lib.rs (API scaffold, incremental)

#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <memory>
#include <utility>
#include <functional>

namespace roxmltree {

struct TextPos {
    uint32_t row = 1;
    uint32_t col = 1;
    TextPos() = default;
    TextPos(uint32_t r, uint32_t c) : row(r), col(c) {}
    bool operator==(const TextPos&) const = default;
};

enum class NodeType { Root, Element, PI, Comment, Text };

struct PI { std::string_view target; std::optional<std::string_view> value; };

struct ExpandedName {
    std::optional<std::string_view> ns_;
    std::string_view name_;
    ExpandedName() = default;
    ExpandedName(std::optional<std::string_view> ns, std::string_view name) : ns_(ns), name_(name) {}
    std::optional<std::string_view> namespace_uri() const { return ns_; }
    std::string_view name() const { return name_; }
    bool operator==(const ExpandedName&) const = default;
};

struct StringStorage {
    std::shared_ptr<std::string> owned;
    std::string_view borrowed;
    bool is_owned = false;
    StringStorage() = default;
    static StringStorage Borrowed(std::string_view s) { StringStorage st; st.borrowed=s; st.is_owned=false; return st; }
    static StringStorage Owned(std::string s) { StringStorage st; st.owned=std::make_shared<std::string>(std::move(s)); st.borrowed=*st.owned; st.is_owned=true; return st; }
    static StringStorage new_owned(std::string_view s) { return Owned(std::string(s)); }
    // An owned string can be mutated in place through `Document::text_mut`
    // (svgtree's `trim_text_nodes` does exactly that), so the cached `borrowed`
    // view must not be used for owned storage: it would keep pointing at the
    // pre-mutation length. Rust's `StringStorage` re-reads the `String` too.
    std::string_view as_str() const {
        return is_owned ? std::string_view(*owned) : borrowed;
    }
    const char* data() const { return as_str().data(); }
    size_t size() const { return as_str().size(); }
    bool operator==(const StringStorage& o) const { return as_str()==o.as_str(); }
};

class Document;
class Node;

class Namespace {
public:
    Namespace(std::optional<std::string_view> name, StringStorage uri) : name_(name), uri_(std::move(uri)) {}
    std::optional<std::string_view> name() const { return name_; }
    std::string_view uri() const { return uri_.as_str(); }
private:
    std::optional<std::string_view> name_;
    StringStorage uri_;
};

struct AttributeData {
    std::optional<uint16_t> ns_idx;
    std::string_view name;
    StringStorage value;
    size_t range_start=0, range_end=0;
    uint16_t qname_len=0;
    uint8_t eq_len=0;
};

class Attribute {
public:
    Attribute() = default;
    Attribute(const Document* doc, const AttributeData* data) : doc_(doc), data_(data) {}
    std::optional<std::string_view> namespace_uri() const;
    std::string_view name() const { return data_ ? data_->name : std::string_view{}; }
    std::string_view value() const { return data_ ? data_->value.as_str() : std::string_view{}; }
    const StringStorage& value_storage() const { static StringStorage empty; return data_?data_->value:empty; }
    std::pair<size_t,size_t> range() const { return data_?std::pair{data_->range_start,data_->range_end}:std::pair<size_t,size_t>{0,0}; }
private:
    const Document* doc_ = nullptr;
    const AttributeData* data_ = nullptr;
};

struct NodeData {
    NodeType type = NodeType::Root;
    uint32_t parent = UINT32_MAX;
    uint32_t prev_sibling = UINT32_MAX;
    uint32_t next_sibling = UINT32_MAX;
    uint32_t first_child = UINT32_MAX;
    uint32_t last_child = UINT32_MAX;
    // element
    std::optional<uint16_t> tag_ns_idx;
    std::string_view tag_name;
    uint32_t attr_start=0, attr_end=0;
    uint32_t ns_start=0, ns_end=0;
    // text/comment/pi
    StringStorage text;
    PI pi;
    size_t range_start=0, range_end=0;
};

class Descendants;
class Children;
class Attributes;
class Namespaces;

class Node {
public:
    Node() = default;
    Node(const Document* doc, uint32_t id) : doc_(doc), id_(id) {}
    bool is_null() const { return doc_ == nullptr; }
    NodeType node_type() const;
    bool is_root() const { return node_type() == NodeType::Root; }
    bool is_element() const { return node_type() == NodeType::Element; }
    bool is_text() const { return node_type() == NodeType::Text; }
    bool is_comment() const { return node_type() == NodeType::Comment; }
    bool is_pi() const { return node_type() == NodeType::PI; }
    const Document& document() const { return *doc_; }
    std::optional<ExpandedName> tag_name() const;
    bool has_tag_name(const ExpandedName& name) const;
    bool has_tag_name(std::string_view name) const;
    std::string_view text() const;
    std::string_view tail() const;
    std::optional<std::string_view> attribute(std::string_view name) const;
    std::optional<std::string_view> attribute(const ExpandedName& name) const;
    Attribute attribute_node(std::string_view name) const;
    bool has_attribute(std::string_view name) const;
    bool has_attribute(const ExpandedName& name) const;
    Attributes attributes() const;
    Namespaces namespaces() const;
    Node parent() const;
    Node parent_element() const;
    Node prev_sibling() const;
    Node next_sibling() const;
    Node prev_sibling_element() const;
    Node next_sibling_element() const;
    Node first_child() const;
    Node last_child() const;
    Node first_element_child() const;
    Node last_element_child() const;
    bool has_children() const;
    Children children() const;
    Descendants descendants() const;
    std::string_view document_text() const;
    size_t range_start() const;
    size_t range_end() const;
    bool operator==(const Node& o) const { return doc_==o.doc_ && id_==o.id_; }
    bool operator!=(const Node& o) const { return !(*this==o); }
    uint32_t id() const { return id_; }
    const NodeData& data() const;
private:
    const Document* doc_ = nullptr;
    uint32_t id_ = 0;
    friend class Document;
};

class Children {
public:
    Children(const Document* doc, uint32_t cur, uint32_t end) : doc_(doc), cur_(cur), end_(end) {}
    class Iter {
    public:
        Iter(const Document* doc, uint32_t cur) : doc_(doc), cur_(cur) {}
        Node operator*() const;
        Iter& operator++();
        bool operator!=(const Iter& o) const { return cur_!=o.cur_; }
    private:
        const Document* doc_; uint32_t cur_;
    };
    Iter begin() const { return Iter(doc_, cur_); }
    Iter end() const { return Iter(doc_, UINT32_MAX); }
private:
    const Document* doc_; uint32_t cur_; uint32_t end_;
};

class Descendants {
public:
    Descendants(const Document* doc, uint32_t root) : doc_(doc), root_(root), cur_(root), done_(false) {}
    class Iter {
    public:
        Iter(const Document* doc, uint32_t root, uint32_t cur, bool done) : doc_(doc), root_(root), cur_(cur), done_(done) {}
        Node operator*() const;
        Iter& operator++();
        bool operator!=(const Iter& o) const { return done_!=o.done_ || cur_!=o.cur_; }
    private:
        void advance();
        const Document* doc_; uint32_t root_; uint32_t cur_; bool done_;
    };
    Iter begin() const { return Iter(doc_, root_, cur_, false); }
    Iter end() const { return Iter(doc_, root_, root_, true); }
private:
    const Document* doc_; uint32_t root_; uint32_t cur_; bool done_;
};

class Attributes {
public:
    Attributes(const Document* doc, uint32_t start, uint32_t end) : doc_(doc), s_(start), e_(end) {}
    class Iter {
    public:
        Iter(const Document* doc, uint32_t i) : doc_(doc), i_(i) {}
        Attribute operator*() const;
        Iter& operator++() { ++i_; return *this; }
        bool operator!=(const Iter& o) const { return i_!=o.i_; }
    private: const Document* doc_; uint32_t i_;
    };
    Iter begin() const { return Iter(doc_, s_); }
    Iter end() const { return Iter(doc_, e_); }
    size_t size() const { return e_>=s_?e_-s_:0; }
    bool empty() const { return size()==0; }
private:
    const Document* doc_; uint32_t s_; uint32_t e_;
};

class Namespaces {
public:
    Namespaces(const Document* doc, uint32_t start, uint32_t end) : doc_(doc), s_(start), e_(end) {}
    class Iter {
    public:
        Iter(const Document* doc, uint32_t i) : doc_(doc), i_(i) {}
        Namespace operator*() const;
        Iter& operator++() { ++i_; return *this; }
        bool operator!=(const Iter& o) const { return i_!=o.i_; }
    private: const Document* doc_; uint32_t i_;
    };
    Iter begin() const { return Iter(doc_, s_); }
    Iter end() const { return Iter(doc_, e_); }
private:
    const Document* doc_; uint32_t s_; uint32_t e_;
};

struct ParsingOptions { bool allow_dtd = false; uint32_t nodes_limit = 1024*1024; };

class Error {
public:
    enum class Kind {
        InvalidXmlPrefixUri, UnexpectedXmlUri, UnexpectedXmlnsUri, InvalidElementNamePrefix,
        DuplicatedNamespace, UnknownNamespace, UnexpectedCloseTag, UnexpectedEntityCloseTag,
        UnknownEntityReference, MalformedEntityReference, EntityReferenceLoop, InvalidAttributeValue,
        DuplicatedAttribute, NoRootNode, UnclosedRootNode, UnexpectedDeclaration, DtdDetected,
        NodesLimitReached, AttributesLimitReached, NamespacesLimitReached, InvalidName, NonXmlChar,
        InvalidChar, InvalidChar2, InvalidString, InvalidExternalID, InvalidComment, InvalidCharacterData,
        UnknownToken, UnexpectedEndOfStream, ParserError
    };
    Kind kind = Kind::ParserError;
    TextPos pos;
    std::string message;
    Error() = default;
    Error(Kind k, TextPos p, std::string m={}) : kind(k), pos(p), message(std::move(m)) {}
};

namespace detail { struct Parser; }

class Document {
public:
    static std::optional<Document> parse(std::string_view text, const ParsingOptions& opt = {}, Error* err = nullptr);
    static std::optional<Document> parse_with_options(std::string_view text, const ParsingOptions& opt, Error* err = nullptr) { return parse(text,opt,err); }

    Node root() const { return Node(this, 0); }
    Node root_element() const;
    Descendants descendants() const { return root().descendants(); }
    Node get_node(uint32_t id) const { return id < nodes_.size() ? Node(this,id) : Node(); }
    std::string_view input_text() const { return text_; }
    TextPos text_pos_at(size_t pos) const;

    const NodeData& node(uint32_t id) const { return nodes_[id]; }
    const AttributeData& attr(uint32_t id) const { return attrs_[id]; }
    const Namespace& ns(uint32_t id) const { return namespaces_[id]; }
    // Port of roxmltree's `namespaces.tree_order`: per-element slices of
    // `namespaces_` in effect, in shadowing order (own declarations first).
    uint16_t ns_order(uint32_t id) const { return ns_order_[id]; }
    const std::vector<uint16_t>& ns_order_all() const { return ns_order_; }
    std::vector<uint16_t>& ns_order_mut() { return ns_order_; }
    std::vector<AttributeData>& attrs_mut() { return attrs_; }
    std::vector<NodeData>& nodes_mut() { return nodes_; }

private:
    std::string text_;
    std::vector<NodeData> nodes_;
    std::vector<AttributeData> attrs_;
    std::vector<Namespace> namespaces_;
    std::vector<uint16_t> ns_order_;
    friend class Node; friend class Attribute; friend class Attributes; friend class Namespaces; friend class Descendants; friend class Children;
    friend std::optional<Document> parse_impl(std::string_view, const ParsingOptions&, Error*);
    friend struct detail::Parser;
};

} // namespace roxmltree
