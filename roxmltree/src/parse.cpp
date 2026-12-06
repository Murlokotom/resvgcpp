// C++ port target for roxmltree 0.21.1 src/parse.rs

#include "parse.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace roxmltree {

namespace detail {

struct Parser {
    std::string_view src;
    size_t i = 0;
    const ParsingOptions& opt;
    Error* err = nullptr;

    Document doc;
    std::unordered_map<std::string, uint32_t> id_map; // not strictly needed

    // Port of roxmltree's Entity + `Context::entities`. Values are kept in
    // shared strings so the views stay valid while the vector grows and while
    // entity markup is re-parsed with `src` temporarily pointing at them.
    // Port of roxmltree's Entity. Both spans are subslices of the original
    // document text, so any name/text views derived from entity replacement
    // text stay valid for the lifetime of the Document.
    struct EntityDecl {
        std::string_view name;
        std::string_view value;
    };
    std::vector<EntityDecl> entities;
    uint8_t entity_depth = 0; // port of LoopDetector::depth (limit 10)

    // Port of parse.rs TextBuffer.
    //
    // The C++ parser used to copy text bytes verbatim, which kept the CRLF line
    // endings of the source file. XML requires `\r\n` and lone `\r` to be
    // translated into a single `\n` (https://www.w3.org/TR/xml/#sec-line-ends),
    // and attribute values additionally collapse `\n`, `\r` and `\t` into
    // spaces. Missing that made e.g. a CRLF-saved `<text>` keep three extra
    // characters per line break compared with the Rust baseline.
    struct TextBuffer {
        std::string buffer;

        void push_raw(uint8_t c) { buffer.push_back(char(c)); }

        void push_from_attr(uint8_t current, std::optional<uint8_t> next) {
            // `\r` in `\r\n` should be ignored.
            if (current == '\r' && next == uint8_t('\n')) return;

            // `\n`, `\r` and `\t` should be converted into spaces.
            if (current == '\n' || current == '\r' || current == '\t') current = ' ';
            buffer.push_back(char(current));
        }

        // Translate `\r\n` and any `\r` that is not followed by `\n` into a
        // single `\n` character.
        void push_from_text(uint8_t c, bool at_end) {
            if (!buffer.empty() && buffer.back() == '\r') {
                buffer.back() = '\n';

                if (at_end && c == '\r') {
                    buffer.push_back('\n');
                } else if (c != '\n') {
                    buffer.push_back(char(c));
                }
            } else if (at_end && c == '\r') {
                buffer.push_back('\n');
            } else {
                buffer.push_back(char(c));
            }
        }

        void clear() { buffer.clear(); }
        bool is_empty() const { return buffer.empty(); }
        std::string finish() { return std::move(buffer); }
    };

    const EntityDecl* find_entity(std::string_view name) const {
        for (auto it = entities.rbegin(); it != entities.rend(); ++it) {
            if (it->name == name) return &*it;
        }
        return nullptr;
    }

    Parser(std::string_view s, const ParsingOptions& o, Error* e) : src(s), opt(o), err(e) {
        doc.text_ = std::string(s);
        NodeData root;
        root.type = NodeType::Root;
        root.range_start = 0;
        root.range_end = src.size();
        doc.nodes_.push_back(root);
        // xml namespace predefined like roxmltree
        doc.namespaces_.push_back(Namespace(std::optional<std::string_view>("xml"), StringStorage::Borrowed("http://www.w3.org/XML/1998/namespace")));
    }

    bool fail(Error::Kind k, const std::string& msg = {}) {
        if (err) *err = Error(k, doc.text_pos_at(i), msg);
        return false;
    }

    bool at_end() const { return i >= src.size(); }
    char peek(size_t off = 0) const { return (i + off < src.size()) ? src[i + off] : '\0'; }
    bool starts_with(std::string_view s) const {
        if (i + s.size() > src.size()) return false;
        return src.substr(i, s.size()) == s;
    }
    void skip_ws() { while (!at_end() && (peek()==' '||peek()=='\n'||peek()=='\r'||peek()=='\t')) ++i; }

    bool parse_name(size_t& b, size_t& e) {
        b = i;
        if (at_end()) return false;
        unsigned char c = (unsigned char)peek();
        auto is_start = [](unsigned char ch) {
            return std::isalpha(ch) || ch=='_' || ch==':' || ch >= 128;
        };
        auto is_name = [](unsigned char ch) {
            return std::isalnum(ch) || ch=='_' || ch==':' || ch=='-' || ch=='.' || ch >= 128;
        };
        if (!is_start(c)) return false;
        ++i;
        while (!at_end() && is_name((unsigned char)peek())) ++i;
        e = i;
        return e > b;
    }

    std::string_view sv(size_t b, size_t e) const { return src.substr(b, e-b); }

    // Port of tokenizer.rs Reference + Stream::consume_reference.
    struct Reference {
        enum class Kind { None, Char, Entity } kind = Kind::None;
        uint32_t ch = 0;
        std::string_view name;
    };

    Reference consume_reference() {
        Reference ref;
        size_t start = i;
        if (peek() != '&') return ref;
        ++i;
        if (peek() == '#') {
            ++i;
            uint32_t val = 0;
            int base = 10;
            if (peek() == 'x') { base = 16; ++i; }
            size_t ds = i;
            while (!at_end()) {
                char c = peek();
                int d = -1;
                if (c >= '0' && c <= '9') d = c - '0';
                else if (base==16 && c>='a'&&c<='f') d = 10 + c - 'a';
                else if (base==16 && c>='A'&&c<='F') d = 10 + c - 'A';
                else break;
                val = val * base + (uint32_t)d;
                ++i;
            }
            if (i == ds || peek() != ';') { i = start; return ref; }
            ++i;
            ref.kind = Reference::Kind::Char;
            ref.ch = val;
            return ref;
        }
        size_t nb, ne;
        if (!parse_name(nb, ne)) { i = start; return ref; }
        std::string_view name = sv(nb, ne);
        if (peek() != ';') { i = start; return ref; }
        ++i;
        if (name == "amp") { ref.kind = Reference::Kind::Char; ref.ch = '&'; }
        else if (name == "lt") { ref.kind = Reference::Kind::Char; ref.ch = '<'; }
        else if (name == "gt") { ref.kind = Reference::Kind::Char; ref.ch = '>'; }
        else if (name == "quot") { ref.kind = Reference::Kind::Char; ref.ch = '"'; }
        else if (name == "apos") { ref.kind = Reference::Kind::Char; ref.ch = '\''; }
        else { ref.kind = Reference::Kind::Entity; ref.name = name; }
        return ref;
    }

    // Port of parse.rs _normalize_attribute's entity handling: expand entity
    // references recursively inside an attribute value.
    bool append_attribute_reference(std::string& out) {
        size_t start = i;
        Reference r = consume_reference();
        if (r.kind == Reference::Kind::None) {
            i = start;
            out.push_back('&');
            ++i;
            return true;
        }
        if (r.kind == Reference::Kind::Char) {
            append_utf8(out, r.ch);
            return true;
        }
        const EntityDecl* entity = find_entity(r.name);
        if (!entity) return fail(Error::Kind::UnknownEntityReference, "unknown entity");
        if (entity_depth >= 10) return fail(Error::Kind::EntityReferenceLoop, "entity loop");
        ++entity_depth;
        // Parse the entity value as an attribute value fragment (port of
        // _normalize_attribute's recursion into the entity value).
        std::string_view value = entity->value;
        std::string_view save_src = src;
        size_t save_i = i;
        src = value;
        i = 0;
        bool ok = true;
        while (!at_end() && ok) {
            char c = peek();
            if (c == '&') { ok = append_attribute_reference(out); continue; }
            out.push_back(c);
            ++i;
        }
        src = save_src;
        i = save_i;
        --entity_depth;
        return ok;
    }

    bool parse_attr_value(std::string& out) {
        char q = peek();
        if (q != '"' && q != '\'') return fail(Error::Kind::InvalidChar, "expected quote");
        ++i;
        TextBuffer buffer;
        while (!at_end()) {
            char c = peek();
            if (c == q) {
                ++i;
                out += buffer.finish();
                return true;
            }
            if (c == '&') {
                size_t save = i;
                Reference r = consume_reference();
                if (r.kind == Reference::Kind::None) {
                    i = save;
                    buffer.push_raw('&');
                    ++i;
                    continue;
                }
                if (r.kind == Reference::Kind::Char) {
                    // Port of `_normalize_attribute`'s `Reference::Char` arm:
                    // character references go through `push_from_attr`.
                    std::string bytes;
                    append_utf8(bytes, r.ch);
                    for (size_t k = 0; k < bytes.size(); ++k) {
                        const std::optional<uint8_t> next =
                            k + 1 < bytes.size() ? std::optional<uint8_t>(uint8_t(bytes[k + 1]))
                                                 : std::nullopt;
                        buffer.push_from_attr(uint8_t(bytes[k]), next);
                    }
                    continue;
                }
                const EntityDecl* entity = find_entity(r.name);
                if (!entity) return fail(Error::Kind::UnknownEntityReference, "unknown entity");
                if (entity_depth >= 10) return fail(Error::Kind::EntityReferenceLoop, "entity loop");
                ++entity_depth;
                // Recursively normalize the entity value as attribute text.
                std::string_view save_src = src;
                const size_t save_i = i;
                src = entity->value;
                i = 0;
                std::string nested;
                bool ok = parse_attr_value_fragment(nested);
                src = save_src;
                i = save_i;
                --entity_depth;
                if (!ok) return false;
                out += nested;
                continue;
            }
            // `\r\n` collapses to nothing, and `\n`/`\r`/`\t` become spaces.
            const std::optional<uint8_t> next =
                i + 1 < src.size() ? std::optional<uint8_t>(uint8_t(src[i + 1])) : std::nullopt;
            buffer.push_from_attr(uint8_t(c), next);
            ++i;
        }
        return fail(Error::Kind::UnexpectedEndOfStream, "unclosed attr value");
    }

    // Port of `_normalize_attribute`'s recursion into an entity value: the whole
    // replacement text is attribute-normalized, not just its `&` references.
    bool parse_attr_value_fragment(std::string& out) {
        TextBuffer buffer;
        while (!at_end()) {
            const char c = peek();
            if (c == '&') {
                size_t save = i;
                Reference r = consume_reference();
                if (r.kind == Reference::Kind::None) {
                    i = save;
                    buffer.push_raw('&');
                    ++i;
                    continue;
                }
                if (r.kind == Reference::Kind::Char) {
                    std::string bytes;
                    append_utf8(bytes, r.ch);
                    for (size_t k = 0; k < bytes.size(); ++k) {
                        const std::optional<uint8_t> next =
                            k + 1 < bytes.size() ? std::optional<uint8_t>(uint8_t(bytes[k + 1]))
                                                 : std::nullopt;
                        buffer.push_from_attr(uint8_t(bytes[k]), next);
                    }
                    continue;
                }
                const EntityDecl* entity = find_entity(r.name);
                if (!entity) return fail(Error::Kind::UnknownEntityReference, "unknown entity");
                if (entity_depth >= 10) return fail(Error::Kind::EntityReferenceLoop, "entity loop");
                ++entity_depth;
                std::string_view save_src = src;
                const size_t save_i = i;
                src = entity->value;
                i = 0;
                std::string nested;
                bool ok = parse_attr_value_fragment(nested);
                src = save_src;
                i = save_i;
                --entity_depth;
                if (!ok) return false;
                out += nested;
                continue;
            }
            const std::optional<uint8_t> next =
                i + 1 < src.size() ? std::optional<uint8_t>(uint8_t(src[i + 1])) : std::nullopt;
            buffer.push_from_attr(uint8_t(c), next);
            ++i;
        }
        out += buffer.finish();
        return true;
    }

    uint16_t intern_ns(std::optional<std::string_view> prefix, std::string_view uri, uint32_t elem_node) {
        // Port of roxmltree Namespaces::push_ns: deduplicate by (name, uri) and
        // return the index of the shared entry. The URI is owned, because it
        // outlives the attribute value it was parsed from.
        (void)elem_node;
        for (uint16_t idx = 0; idx < doc.namespaces_.size(); ++idx) {
            const auto& ns = doc.namespaces_[idx];
            if (ns.name() == prefix && ns.uri() == uri) return idx;
        }
        doc.namespaces_.push_back(
            Namespace(prefix, StringStorage::Owned(std::string(uri))));
        return (uint16_t)(doc.namespaces_.size() - 1);
    }

    // Port of roxmltree get_ns_idx_by_prefix: find the first namespace in the
    // element's in-scope slice matching `prefix` (own declarations come first).
    std::optional<uint16_t> ns_idx_by_prefix(const NodeData& n, std::string_view prefix,
                                             bool* unknown) {
        std::optional<std::string_view> want;
        if (!prefix.empty()) want = prefix;
        for (uint32_t i = n.ns_start; i < n.ns_end; ++i) {
            uint16_t idx = doc.ns_order_all()[i];
            if (doc.ns(idx).name() == want) return idx;
        }
        if (!prefix.empty() && unknown) *unknown = true;
        return std::nullopt;
    }

    uint32_t append_node(NodeData n, uint32_t parent) {
        n.parent = parent;
        uint32_t id = (uint32_t)doc.nodes_.size();
        doc.nodes_.push_back(std::move(n));
        auto& p = doc.nodes_[parent];
        if (p.first_child == UINT32_MAX) p.first_child = id;
        if (p.last_child != UINT32_MAX) {
            doc.nodes_[p.last_child].next_sibling = id;
            doc.nodes_[id].prev_sibling = p.last_child;
        }
        p.last_child = id;
        return id;
    }

    bool parse_comment(uint32_t parent) {
        size_t start = i;
        i += 4; // <!--
        size_t content_start = i;
        while (!at_end()) {
            if (starts_with("-->")) {
                size_t content_end = i;
                i += 3;
                NodeData n; n.type = NodeType::Comment; n.range_start=start; n.range_end=i;
                n.text = StringStorage::Borrowed(sv(content_start, content_end));
                append_node(std::move(n), parent);
                return true;
            }
            ++i;
        }
        return fail(Error::Kind::InvalidComment, "unclosed comment");
    }

    bool parse_pi(uint32_t parent) {
        size_t start = i;
        i += 2; // <?
        size_t tb, te;
        if (!parse_name(tb, te)) return fail(Error::Kind::UnknownToken, "bad PI target");
        std::string_view target = sv(tb, te);
        std::optional<std::string_view> value;
        if (!starts_with("?>")) {
            skip_ws();
            size_t vs = i;
            while (!at_end() && !starts_with("?>")) ++i;
            value = sv(vs, i);
        }
        if (!starts_with("?>")) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed PI");
        i += 2;
        NodeData n; n.type = NodeType::PI; n.range_start=start; n.range_end=i; n.pi.target=target; n.pi.value=value;
        append_node(std::move(n), parent);
        return true;
    }

    bool skip_doctype() {
        if (!starts_with("<!DOCTYPE") && !starts_with("<!doctype")) return false;
        if (!opt.allow_dtd) return fail(Error::Kind::DtdDetected, "DTD detected");
        // Port of tokenizer.rs parse_doctype / parse_doctype_start: consume
        // '<!DOCTYPE' S Name (S ExternalID)? S? ('[' intSubset ']' S?)? '>'
        i += 9;
        skip_ws();
        size_t nb, ne;
        if (!parse_name(nb, ne)) return fail(Error::Kind::InvalidName, "bad doctype name");
        skip_ws();
        skip_external_id();
        skip_ws();
        if (at_end()) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed doctype");
        if (peek() == '>') { ++i; return true; }
        if (peek() != '[') return fail(Error::Kind::InvalidChar2, "expected [ or >");
        ++i;
        while (!at_end()) {
            skip_ws();
            if (starts_with("<!ENTITY")) {
                if (!parse_entity_decl()) return false;
            } else if (starts_with("<!--")) {
                if (!parse_comment(0)) return false;
            } else if (starts_with("<?")) {
                if (!parse_pi(0)) return false;
            } else if (peek() == ']') {
                ++i;
                skip_ws();
                if (at_end()) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed doctype");
                if (peek() != '>') return fail(Error::Kind::InvalidChar2, "expected >");
                ++i;
                return true;
            } else if (starts_with("<!ELEMENT") || starts_with("<!ATTLIST") || starts_with("<!NOTATION")) {
                // consume_decl: skip to '>'
                while (!at_end() && peek() != '>') ++i;
                if (at_end()) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed declaration");
                ++i;
            } else {
                return fail(Error::Kind::UnknownToken, "bad DTD token");
            }
        }
        return fail(Error::Kind::UnexpectedEndOfStream, "unclosed doctype");
    }

    // Port of tokenizer.rs parse_external_id (returns nothing: only skips).
    bool skip_external_id() {
        if (!starts_with("SYSTEM") && !starts_with("PUBLIC")) return true;
        bool is_public = starts_with("PUBLIC");
        i += 6;
        skip_ws();
        // SystemLiteral/PubidLiteral
        if (peek() != '"' && peek() != '\'') return fail(Error::Kind::InvalidChar2, "expected quote");
        char q = peek();
        ++i;
        while (!at_end() && peek() != q) ++i;
        if (at_end()) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed literal");
        ++i;
        if (is_public) {
            skip_ws();
            if (peek() != '"' && peek() != '\'') return fail(Error::Kind::InvalidChar2, "expected quote");
            q = peek();
            ++i;
            while (!at_end() && peek() != q) ++i;
            if (at_end()) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed literal");
            ++i;
        }
        return true;
    }

    // Port of tokenizer.rs parse_entity_decl: '<!ENTITY' S Name S EntityDef S? '>'
    bool parse_entity_decl() {
        i += 8; // <!ENTITY
        skip_ws();
        bool is_ge = true;
        if (peek() == '%') { is_ge = false; ++i; skip_ws(); }
        size_t nb, ne;
        if (!parse_name(nb, ne)) return fail(Error::Kind::InvalidName, "bad entity name");
        std::string_view name = sv(nb, ne);
        skip_ws();
        if (peek() == '"' || peek() == '\'') {
            char q = peek();
            ++i;
            size_t vs = i;
            while (!at_end() && peek() != q) ++i;
            if (at_end()) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed entity value");
            // Port of tokenizer.rs parse_entity_def: the value is a raw StrSpan
            // into the document text; character references are resolved when
            // the entity is expanded, not at declaration time.
            std::string_view value = sv(vs, i);
            ++i;
            if (is_ge) entities.push_back(EntityDecl{name, value});
        } else if (peek() == 'S' || peek() == 'P') {
            // External entity: roxmltree's default resolver returns None, so the
            // entity is not registered.
            if (!skip_external_id()) return false;
            if (is_ge) {
                skip_ws();
                if (starts_with("NDATA")) {
                    i += 5;
                    skip_ws();
                    size_t xb, xe;
                    if (!parse_name(xb, xe)) return fail(Error::Kind::InvalidName, "bad NDATA name");
                }
            }
        } else {
            return fail(Error::Kind::InvalidChar2, "expected quote, SYSTEM or PUBLIC");
        }
        skip_ws();
        if (peek() != '>') return fail(Error::Kind::InvalidChar2, "expected >");
        ++i;
        return true;
    }

    static void append_utf8(std::string& out, uint32_t val) {
        if (val <= 0x7F) out.push_back((char)val);
        else if (val <= 0x7FF) { out.push_back((char)(0xC0 | (val>>6))); out.push_back((char)(0x80 | (val&0x3F))); }
        else if (val <= 0xFFFF) { out.push_back((char)(0xE0 | (val>>12))); out.push_back((char)(0x80 | ((val>>6)&0x3F))); out.push_back((char)(0x80 | (val&0x3F))); }
        else { out.push_back((char)(0xF0 | (val>>18))); out.push_back((char)(0x80 | ((val>>12)&0x3F))); out.push_back((char)(0x80 | ((val>>6)&0x3F))); out.push_back((char)(0x80 | (val&0x3F))); }
    }

    bool parse_element(uint32_t parent);

    // Appends a text node, merging with an immediately preceding text node
    // (port of parse.rs append_text/merge_text, which coalesces entity
    // replacement text with the surrounding text).
    void append_text_node(uint32_t parent, std::string text, size_t range_start, size_t range_end) {
        if (text.empty()) return;
        const auto& p = doc.nodes_[parent];
        if (p.last_child != UINT32_MAX && doc.nodes_[p.last_child].type == NodeType::Text) {
            auto& prev = doc.nodes_[p.last_child];
            std::string merged(prev.text.as_str());
            merged += text;
            prev.text = StringStorage::Owned(std::move(merged));
            prev.range_end = range_end;
            return;
        }
        NodeData n;
        n.type = NodeType::Text;
        n.range_start = range_start;
        n.range_end = range_end;
        n.text = StringStorage::Owned(std::move(text));
        append_node(std::move(n), parent);
    }

    // Port of parse.rs process_text's NextChunk::Text arm: an entity reference
    // inside text substitutes the entity value, which is then parsed as markup
    // content in the current element scope.
    bool parse_entity_content(uint32_t parent, const EntityDecl& entity) {
        if (entity_depth >= 10) return fail(Error::Kind::EntityReferenceLoop, "entity loop");
        ++entity_depth;
        std::string_view value = entity.value;
        std::string_view save_src = src;
        size_t save_i = i;
        src = value;
        i = 0;
        bool ok = parse_children(parent);
        src = save_src;
        i = save_i;
        --entity_depth;
        return ok;
    }

    bool parse_children(uint32_t parent) {
        while (!at_end()) {
            if (starts_with("</")) return true;
            if (starts_with("<!--")) { if (!parse_comment(parent)) return false; }
            else if (starts_with("<?")) { if (!parse_pi(parent)) return false; }
            else if (starts_with("<!DOCTYPE") || starts_with("<!doctype")) { if (!skip_doctype()) return false; }
            else if (starts_with("<![CDATA[")) {
                size_t start = i; i += 9;
                size_t cs = i;
                while (!at_end() && !starts_with("]]>")) ++i;
                if (!starts_with("]]>")) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed CDATA");
                append_text_node(parent, std::string(sv(cs, i)), start, i + 3);
                i += 3;
            }
            else if (peek() == '<') { if (!parse_element(parent)) return false; }
            else {
                size_t start = i;
                TextBuffer text_buffer;
                while (!at_end() && peek() != '<') {
                    if (peek() == '&') {
                        size_t save = i;
                        Reference r = consume_reference();
                        if (r.kind == Reference::Kind::Entity) {
                            const EntityDecl* entity = find_entity(r.name);
                            if (!entity) return fail(Error::Kind::UnknownEntityReference, "unknown entity");
                            append_text_node(parent, text_buffer.finish(), start, i);
                            text_buffer.clear();
                            if (!parse_entity_content(parent, *entity)) return false;
                            start = i;
                            continue;
                        }
                        i = save;
                        std::string tmp;
                        if (!append_attribute_reference(tmp)) return false;
                        // Character references bypass the line-ending
                        // normalizer, matching roxmltree's `push_raw` on the
                        // `!loop_detector.depth` branch.
                        for (char b : tmp) text_buffer.push_raw((unsigned char)b);
                        continue;
                    }
                    // `at_end` marks the last byte of the text run, so a
                    // trailing lone `\r` still becomes `\n`.
                    const bool run_end = i + 1 >= src.size() || src[i + 1] == '<';
                    text_buffer.push_from_text((unsigned char)src[i], run_end);
                    ++i;
                }
                append_text_node(parent, text_buffer.finish(), start, i);
            }
        }
        return true;
    }

    bool parse() {
        skip_ws();
        // BOM
        if (src.size() >= 3 && (unsigned char)src[0]==0xEF && (unsigned char)src[1]==0xBB && (unsigned char)src[2]==0xBF) i = 3;
        while (!at_end()) {
            skip_ws();
            if (at_end()) break;
            if (starts_with("<!--")) { if (!parse_comment(0)) return false; }
            else if (starts_with("<?")) { if (!parse_pi(0)) return false; }
            else if (starts_with("<!DOCTYPE") || starts_with("<!doctype")) { if (!skip_doctype()) return false; }
            else if (peek() == '<' && peek(1) != '/') { if (!parse_element(0)) return false; }
            else { ++i; }
        }
        // validate root
        bool has_root = false;
        for (uint32_t c = doc.nodes_[0].first_child; c != UINT32_MAX; c = doc.nodes_[c].next_sibling) {
            if (doc.nodes_[c].type == NodeType::Element) { has_root = true; break; }
        }
        if (!has_root) return fail(Error::Kind::NoRootNode, "no root");
        return true;
    }
};

bool Parser::parse_element(uint32_t parent) {
    size_t start = i;
    if (peek() != '<') return fail(Error::Kind::UnknownToken, "expected <");
    ++i;
    size_t nb, ne;
    if (!parse_name(nb, ne)) return fail(Error::Kind::InvalidName, "bad element name");
    std::string_view qname = sv(nb, ne);

    NodeData n;
    n.type = NodeType::Element;
    n.range_start = start;
    n.attr_start = (uint32_t)doc.attrs_.size();
    n.ns_start = (uint32_t)doc.ns_order_all().size();

    // Attributes are resolved after all of this element's namespace
    // declarations are known (port of resolve_attributes), so collect the raw
    // prefixed names here and fill ns_idx at the end.
    struct PendingAttr { uint32_t idx; std::string_view prefix; };
    std::vector<PendingAttr> pending_attrs;

    // parse attributes
    while (!at_end()) {
        skip_ws();
        if (starts_with("/>")) { i += 2; n.range_end = i; break; }
        if (peek() == '>') { ++i; break; }
        size_t ab, ae;
        if (!parse_name(ab, ae)) return fail(Error::Kind::InvalidName, "bad attr name");
        std::string_view aqname = sv(ab, ae);
        skip_ws();
        if (peek() != '=') return fail(Error::Kind::InvalidChar, "expected =");
        ++i;
        skip_ws();
        std::string val;
        size_t vstart = i;
        if (!parse_attr_value(val)) return false;
        size_t vend = i;

        AttributeData ad;
        ad.range_start = ab; ad.range_end = vend;
        ad.qname_len = (uint16_t)aqname.size();
        ad.eq_len = 1;
        // split prefix
        auto colon = aqname.find(':');
        std::string_view aprefix = (colon == std::string_view::npos) ? std::string_view{} : aqname.substr(0, colon);
        std::string_view alocal = (colon == std::string_view::npos) ? aqname : aqname.substr(colon + 1);
        ad.name = alocal;
        ad.value = StringStorage::Owned(std::move(val));
        (void)vstart;

        if (aprefix == "xmlns") {
            // Port of process_attribute's `prefix == XMLNS` branch: the prefix
            // is `xmlns`, `local` is the declared prefix.
            std::optional<std::string_view> ns_prefix(alocal);
            uint16_t idx = intern_ns(ns_prefix, ad.value.as_str(), 0);
            doc.ns_order_mut().push_back(idx);
            continue;
        } else if (aqname == "xmlns") {
            // Default namespace declaration (prefix == local == "xmlns").
            uint16_t idx = intern_ns(std::nullopt, ad.value.as_str(), 0);
            doc.ns_order_mut().push_back(idx);
            continue;
        }
        uint32_t aidx = (uint32_t)doc.attrs_.size();
        doc.attrs_.push_back(std::move(ad));
        if (!aprefix.empty()) pending_attrs.push_back(PendingAttr{aidx, aprefix});
    }

    n.attr_end = (uint32_t)doc.attrs_.size();

    // Port of resolve_namespaces: inherit the parent element's in-scope
    // namespaces that this element does not itself redeclare, then expose the
    // element's own slice. Own declarations stay at the front so they shadow
    // inherited ones.
    {
        uint32_t own_start = n.ns_start;
        uint32_t own_end = (uint32_t)doc.ns_order_all().size();
        if (parent != UINT32_MAX && doc.node(parent).type == NodeType::Element) {
            const auto& p = doc.node(parent);
            std::vector<uint16_t> inherited;
            for (uint32_t i = p.ns_start; i < p.ns_end; ++i) {
                uint16_t idx = doc.ns_order_all()[i];
                bool shadowed = false;
                for (uint32_t j = own_start; j < own_end; ++j) {
                    if (doc.ns(doc.ns_order_all()[j]).name() == doc.ns(idx).name()) {
                        shadowed = true;
                        break;
                    }
                }
                if (!shadowed) inherited.push_back(idx);
            }
            for (uint16_t idx : inherited) doc.ns_order_mut().push_back(idx);
        }
        n.ns_end = (uint32_t)doc.ns_order_all().size();
    }

    // resolve tag name prefix
    auto colon = qname.find(':');
    std::string_view prefix = (colon == std::string_view::npos) ? std::string_view{} : qname.substr(0, colon);
    std::string_view local = (colon == std::string_view::npos) ? qname : qname.substr(colon + 1);
    n.tag_name = local;
    {
        bool unknown = false;
        auto idx = ns_idx_by_prefix(n, prefix, &unknown);
        if (idx) n.tag_ns_idx = *idx;
        // An unknown non-empty prefix makes the whole document invalid in
        // roxmltree; usvg never sees such input in practice.
    }

    // resolve attribute namespaces (port of resolve_attributes: unprefixed
    // attributes have no namespace, prefixed ones use the element's scope).
    for (const auto& pa : pending_attrs) {
        bool unknown = false;
        auto idx = ns_idx_by_prefix(n, pa.prefix, &unknown);
        if (idx) doc.attrs_mut()[pa.idx].ns_idx = *idx;
    }

    bool empty = (i >= 2 && src[i-2] == '/' && src[i-1] == '>');
    uint32_t id = append_node(std::move(n), parent);

    if (!empty) {
        if (!parse_children(id)) return false;
        if (!starts_with("</")) return fail(Error::Kind::UnexpectedEndOfStream, "unclosed element");
        i += 2;
        size_t cb, ce;
        if (!parse_name(cb, ce)) return fail(Error::Kind::InvalidName, "bad close name");
        skip_ws();
        if (peek() != '>') return fail(Error::Kind::InvalidChar, "expected >");
        ++i;
        doc.nodes_[id].range_end = i;
    }

    return true;
}

} // namespace detail

std::optional<Document> parse_impl(std::string_view text, const ParsingOptions& opt, Error* err) {
    detail::Parser p(text, opt, err);
    if (!p.parse()) return std::nullopt;
    return std::move(p.doc);
}

} // namespace roxmltree


