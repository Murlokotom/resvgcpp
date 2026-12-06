// Port of resvg/crates/usvg/src/parser/mod.rs

#include "parser/mod.hpp"
#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/mod.hpp"

#include <array>
#include <vector>
#include <zlib.h>

namespace usvg {

// Port of parser/mod.rs decompress_svgz (`flate2::read::GzDecoder`).
// Uses zlib's gzip reader, which is byte-compatible with flate2's miniz backend
// for the single-member gzip streams produced by SVGZ tools.
std::optional<std::vector<uint8_t>> decompress_svgz(const uint8_t* data, size_t len) {
    z_stream stream{};
    // `16 + MAX_WBITS` selects gzip framing (RFC 1952) instead of raw zlib.
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) return std::nullopt;

    std::vector<uint8_t> decoded;
    decoded.reserve(len * 2);

    stream.next_in = const_cast<Bytef*>(data);
    stream.avail_in = static_cast<uInt>(len);

    std::array<uint8_t, 8192> chunk{};
    int ret = Z_OK;
    while (ret != Z_STREAM_END) {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<uInt>(chunk.size());
        ret = inflate(&stream, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&stream);
            return std::nullopt;
        }
        decoded.insert(decoded.end(), chunk.data(),
                       chunk.data() + (chunk.size() - stream.avail_out));
    }

    inflateEnd(&stream);
    return decoded;
}

// Port of `std::str::from_utf8` validation (Rust std). Returns true when the
// byte range is valid UTF-8. Needed by Tree::from_data (parser/mod.rs line 117).
bool is_valid_utf8(const uint8_t* data, size_t len) {
    size_t i = 0;
    while (i < len) {
        uint8_t c = data[i];
        if (c < 0x80) { // 0xxxxxxx
            ++i;
        } else if ((c & 0xE0) == 0xC0) { // 110xxxxx 10xxxxxx
            if (i + 1 >= len || (data[i + 1] & 0xC0) != 0x80) return false;
            // Rust std::str::from_utf8 also rejects overlong encodings and
            // surrogates; do the same (2-byte sequences must be >= U+0080).
            uint32_t cp = (static_cast<uint32_t>(c & 0x1F) << 6) | (data[i + 1] & 0x3F);
            if (cp < 0x80) return false;
            i += 2;
        } else if ((c & 0xF0) == 0xE0) { // 1110xxxx 10xxxxxx 10xxxxxx
            if (i + 2 >= len || (data[i + 1] & 0xC0) != 0x80 || (data[i + 2] & 0xC0) != 0x80)
                return false;
            uint32_t cp = (static_cast<uint32_t>(c & 0x0F) << 12) |
                          (static_cast<uint32_t>(data[i + 1] & 0x3F) << 6) | (data[i + 2] & 0x3F);
            if (cp < 0x800) return false;           // overlong
            if (cp >= 0xD800 && cp <= 0xDFFF) return false; // surrogate
            i += 3;
        } else if ((c & 0xF8) == 0xF0) { // 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
            if (i + 3 >= len || (data[i + 1] & 0xC0) != 0x80 || (data[i + 2] & 0xC0) != 0x80 ||
                (data[i + 3] & 0xC0) != 0x80)
                return false;
            uint32_t cp = (static_cast<uint32_t>(c & 0x07) << 18) |
                          (static_cast<uint32_t>(data[i + 1] & 0x3F) << 12) |
                          (static_cast<uint32_t>(data[i + 2] & 0x3F) << 6) | (data[i + 3] & 0x3F);
            if (cp < 0x10000 || cp > 0x10FFFF) return false; // overlong / out of range
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

std::optional<Tree> Tree::from_data(const uint8_t* data, size_t len, const Options& opt,
                                    ErrorKind* error_kind) {
    // Port of parser/mod.rs Tree::from_data: gzip data is decompressed (the
    // `svgz` feature is always enabled in the C++ port), then parsed as UTF-8.
    if (error_kind) *error_kind = ErrorKind::ParsingFailed;
    if (len >= 2 && data[0] == 0x1f && data[1] == 0x8b) {
        auto decoded = decompress_svgz(data, len);
        if (!decoded) {
            // Error::MalformedGZip.
            if (error_kind) *error_kind = ErrorKind::MalformedGZip;
            return std::nullopt;
        }
        if (!is_valid_utf8(decoded->data(), decoded->size())) {
            // Error::NotAnUtf8Str.
            if (error_kind) *error_kind = ErrorKind::NotAnUtf8Str;
            return std::nullopt;
        }
        std::string_view text(reinterpret_cast<const char*>(decoded->data()), decoded->size());
        return from_str(text, opt, error_kind);
    }
    if (!is_valid_utf8(data, len)) {
        // Error::NotAnUtf8Str.
        if (error_kind) *error_kind = ErrorKind::NotAnUtf8Str;
        return std::nullopt;
    }
    std::string_view text(reinterpret_cast<const char*>(data), len);
    return from_str(text, opt, error_kind);
}

std::optional<Tree> Tree::from_data_nested(const uint8_t* data, size_t len, const Options& opt,
                                          ErrorKind* error_kind) {
    // Port of parser/mod.rs Tree::from_data_nested: a nested SVG must not
    // resolve external image files, so `resources_dir` is cleared and the
    // string resolver always returns `None` (data URLs are still forwarded to
    // the caller's data resolver).
    Options nested_opt;
    nested_opt.resources_dir = std::nullopt;
    nested_opt.dpi = opt.dpi;
    nested_opt.font_size = opt.font_size;
    nested_opt.languages = opt.languages;
    nested_opt.shape_rendering = opt.shape_rendering;
    nested_opt.text_rendering = opt.text_rendering;
    nested_opt.image_rendering = opt.image_rendering;
    nested_opt.default_size = opt.default_size;
    nested_opt.max_depth = opt.max_depth;
    // Note: `..Options::default()` in Rust keeps the default font family and
    // drops `style_sheet`, which is what the fresh `Options` above does.
    // The font database and resolver are forwarded, though: a nested SVG still
    // has to shape its own text, and Rust passes `opt.fontdb.clone()` plus a
    // resolver that forwards to the caller's (`parser/mod.rs`).
    nested_opt.fontdb = opt.fontdb;
    if (opt.font_resolver.select_font) {
        const auto select_font = opt.font_resolver.select_font;
        nested_opt.font_resolver.select_font = select_font;
    }
    if (opt.font_resolver.select_fallback) {
        const auto select_fallback = opt.font_resolver.select_fallback;
        nested_opt.font_resolver.select_fallback = select_fallback;
    }
    nested_opt.image_href_resolver.resolve_data = opt.image_href_resolver.resolve_data;
    // External images should be ignored.
    nested_opt.image_href_resolver.resolve_string = [](const std::string&, const Options&) {
        return std::optional<ImageKind>{};
    };
    return from_data(data, len, nested_opt, error_kind);
}

std::optional<Tree> Tree::from_str(std::string_view text, const Options& opt,
                                   ErrorKind* error_kind) {
    roxmltree::ParsingOptions xml_opt;
    xml_opt.allow_dtd = true;
    auto xml = roxmltree::Document::parse(text, xml_opt);
    if (!xml) {
        if (error_kind) *error_kind = ErrorKind::ParsingFailed;
        return std::nullopt;
    }
    auto doc = svgtree::Document::parse(*xml, opt.style_sheet, opt.max_depth);
    if (!doc) {
        if (error_kind) *error_kind = ErrorKind::ParsingFailed;
        return std::nullopt;
    }
    std::optional<Tree> tree = parser::converter::convert_doc(*doc, opt, error_kind);
    if (!tree) return tree;

    // Remember what this tree was built from so `apply_style_sheet` can rebuild
    // it. Trees from `from_xmltree` (the Rust equivalent) never get this, which
    // is why `apply_style_sheet` reports failure for them.
    tree->source_.assign(text.data(), text.size());
    tree->source_options_ = std::make_shared<Options>(opt);
    return tree;
}

// ---------------------------------------------------------------- restyling

namespace {

// Concatenates the applied stylesheets. simplecss keeps `string_view`s into the
// text it parsed, so the result must outlive the `StyleSheet` built from it.
std::string join_style_sheets(const std::vector<std::string>& sheets) {
    std::string out;
    for (const std::string& sheet : sheets) {
        out.append(sheet);
        out.push_back('\n');
    }
    return out;
}

} // namespace

bool Tree::apply_style_sheet(std::string_view css) {
    // Only trees parsed from bytes can be rebuilt; `from_xmltree` has no source.
    if (!source_options_ || source_.empty()) return false;

    std::vector<std::string> next = applied_style_sheets_;
    if (css.empty()) {
        // An empty sheet clears everything, restoring the original document.
        next.clear();
    } else {
        next.emplace_back(css);
    }

    const std::string joined = join_style_sheets(next);

    Options opt = *source_options_;
    opt.style_sheet = joined.empty() ? std::nullopt
                                     : std::optional<std::string>(joined);

    // Rebuild through the normal parse path so every CSS feature the document
    // itself supports (selectors, combinators, `first-child`, `!important`,
    // specificity) applies to the injected sheet too. This is one parse per
    // call, which is what lunasvg's `applyStyleSheet` also costs.
    auto rebuilt = Tree::from_str(source_, opt, nullptr);
    if (!rebuilt) return false;

    // Keep the source/options/stylesheet state on the new tree; `from_str` set
    // source_ and source_options_ from the options it was given, so only the
    // applied list needs to move over.
    rebuilt->applied_style_sheets_ = std::move(next);

    *this = std::move(*rebuilt);
    return true;
}

// Port of tree/mod.rs node_by_id (free function).
static const Node* node_by_id_in(const Group& parent, std::string_view id) {
    for (const Node& child : parent.children) {
        if (child.id() == id) {
            return &child;
        }

        if (auto* g = std::get_if<std::shared_ptr<Group>>(&child.v)) {
            if (*g) {
                if (const Node* n = node_by_id_in(**g, id)) {
                    return n;
                }
            }
        }
    }

    return nullptr;
}

// Port of tree/mod.rs Tree::node_by_id.
const Node* Tree::node_by_id(std::string_view id) const {
    if (id.empty()) {
        return nullptr;
    }

    return node_by_id_in(*root, id);
}

} // namespace usvg
