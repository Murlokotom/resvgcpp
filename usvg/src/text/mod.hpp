// Port of usvg/src/text/mod.rs (the font resolver and `has_char`).
//
// `mod.rs` also holds `convert`, which drives `layout::layout_text` and
// `flatten::flatten`; that arrives with those two files. This TU covers the
// resolver surface `layout.rs` calls: `FontResolver` with its default selectors
// and `has_char`.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fontdb/src/lib.hpp"
#include "tree/text.hpp"

namespace usvg::text {

/// Port of `FontSelectionFn`.
using FontSelectionFn =
    std::function<std::optional<fontdb::ID>(const Font&, std::shared_ptr<fontdb::Database>&)>;

/// Port of `FallbackSelectionFn`.
using FallbackSelectionFn = std::function<std::optional<fontdb::ID>(
    uint32_t c, const std::vector<fontdb::ID>& used, std::shared_ptr<fontdb::Database>&)>;

/// Port of `FontResolver`.
struct FontResolver {
    /// The selector used for a generic `Font` specification.
    FontSelectionFn select_font;
    /// The selector used to find a fallback for a character.
    FallbackSelectionFn select_fallback;

    /// Port of `FontResolver::default`.
    static FontResolver make_default();
    /// Port of `FontResolver::default_font_selector`.
    static FontSelectionFn default_font_selector();
    /// Port of `FontResolver::default_fallback_selector`.
    static FallbackSelectionFn default_fallback_selector();
};

/// Port of `FontdbResolver`: a `FontResolver` that selects from a
/// `fontdb::Database`.
///
/// Upstream this is a distinct type holding a lazy `Database` and a
/// key-per-face map; here the default selectors already do exactly that against
/// a `shared_ptr<Database>`, so the type is a named alias rather than a second
/// implementation. The one thing it adds is `system()`, which loads the system
/// fonts the way the crate does.
///
/// C++ deviation: the Rust type carries its own `LazyLock<FontdbState>`; the port
/// borrows the `Database` from the caller (which `resvg`'s C API owns), so a
/// `FontdbResolver` is a `FontResolver` and nothing more.
using FontdbResolver = FontResolver;

/// Port of `has_char`: whether the face's selected Unicode cmap maps `c`.
///
/// Built from a `FontRef` over the face data, the same way `usvg` does it (it
/// deliberately avoids constructing the owned font for every fallback candidate).
bool has_char(const fontdb::Database& fontdb, fontdb::ID id, uint32_t c);

/// Port of `mod.rs::convert`: lays out the text and then flattens it, filling
/// `layouted`, the four bounding boxes and `flattened`.
///
/// `cache` is the `usvg::Cache`, which owns the `FontCache`; the port passes the
/// font cache directly since that is all `convert` uses.
std::optional<bool> convert(Text& text, const FontResolver& resolver, class FontCache& fonts);

} // namespace usvg::text
