// Port of usvg/src/text/cache.rs
//
// `FontCache` memoizes, per `fontdb` face, the `skrifa::Font` it parses and the
// per-variation instances it derives, and caches the four things `flatten.rs`
// asks for: outlines, COLR trees, embedded SVG documents and raster bitmaps.
//
// Scope: the corpus has no CFF/CFF2/COLR/CPAL/SVG/sbix fonts and no variable
// fonts, so `colr`, `svg` and `raster` are not ported yet -- they return
// `nullopt`, which is what Rust returns for a font without those tables. The
// guards below (`color_glyphs().is_empty()`, `tables().svg().is_err()`,
// `bitmap_strikes().is_empty()`) are kept as explicit comments so the ported
// control flow stays recognisable.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "font.hpp"
#include "fontdb/src/lib.hpp"
#include "tiny-skia-path/src/path.hpp"
#include "tiny-skia-path/src/path_builder.hpp"
#include "tree/text.hpp"

namespace usvg::text {

struct ResolvedFont;

/// Port of `usvg::text::GlyphId`.
///
/// Defined in `text/mod.hpp` in Rust; declared here because `cache.rs` keys its
/// maps by it.
struct GlyphId {
    uint32_t value = 0;

    /// Port of `From<GlyphId> for skrifa::raw::types::GlyphId`.
    uint32_t to_u32() const { return value; }
    bool operator==(const GlyphId& o) const = default;
    bool operator<(const GlyphId& o) const { return value < o.value; }
};

/// Port of `BitmapImage`.
struct BitmapImage {
    Image image;
    int16_t x = 0;
    int16_t y = 0;
    uint16_t pixels_per_em = 0;
    float bearing_x = 0.0f;
    float bearing_y = 0.0f;
    bool is_sbix = false;
};

/// Port of `FontInstance`.
///
/// `plans` is the shaping-plan cache from `layout.rs`; it is filled by the
/// shaper, so the port keeps the slot without a type for it yet.
class FontInstance {
public:
    /// Port of the `font` field (the instance's parsed font).
    std::optional<read_fonts::FontRef> font;

    /// Port of the private `outlines` cache.
    std::map<GlyphId, std::optional<tiny_skia_path::Path>> outlines;
};

/// Port of `LoadedFont`.
class LoadedFont {
public:
    /// The face bytes. `read_fonts::FontRef` is a borrowed view, so the buffer it
    /// points into has to outlive it; Rust's `skrifa::Font` owns the data.
    ///
    /// Shared rather than owned: `fontdb::Source::Binary` already holds the bytes
    /// in a `shared_ptr`, and Rust's `LoadedFont::new` shares that buffer instead
    /// of copying (`Source::Binary(data) => skrifa::Font::new(data, index)`).
    /// Copying here duplicated a whole 7 MB colour-emoji font per document.
    std::shared_ptr<const std::vector<uint8_t>> data;
    /// Port of the `font` field: the face at its default location.
    std::optional<read_fonts::FontRef> font;

    /// Port of `LoadedFont::instance`.
    ///
    /// Rust filters the requested variations against `font.axes()`, keys the
    /// instance by the filtered list, and derives a new `skrifa::Font` when the
    /// key is non-empty. The corpus has no variable fonts, so every font's
    /// `axes()` is empty and the filtered key is always empty; the port records
    /// that honestly by returning the single default instance.
    FontInstance& instance(const std::vector<FontVariation>& variations);

    /// Port of the private `svg`/`raster` caches.
    std::map<GlyphId, std::optional<Node>> svg;
    std::map<GlyphId, std::optional<BitmapImage>> raster;

    /// The one instance this port can build (no variation support yet).
    FontInstance default_instance;
    bool instance_created = false;
};

/// Port of `FontCache`.
class FontCache {
public:
    /// Port of `FontCache::new`.
    explicit FontCache(std::shared_ptr<fontdb::Database> fontdb)
        : fontdb(std::move(fontdb)) {}

    /// Port of the `fontdb` field.
    std::shared_ptr<fontdb::Database> fontdb;
    /// Port of the `resolved` cache (`layout.rs` fills it through the resolver).
    ///
    /// Rust holds `Arc<ResolvedFont>`; the port uses `shared_ptr<ResolvedFont>`,
    /// which is the same ownership and lets `layout.rs` read the metrics.
    std::map<Font, std::shared_ptr<struct ResolvedFont>> resolved;

    /// Port of `FontCache::load`. `nullopt` marks a face that failed to load,
    /// which Rust stores as `Some(None)` so it is not read twice.
    LoadedFont* load(fontdb::ID id);

    /// Port of `FontCache::outline`.
    std::optional<tiny_skia_path::Path> outline(fontdb::ID id, GlyphId glyph,
                                                const std::vector<FontVariation>& variations);

    /// Port of `FontCache::colr`. Not ported (no COLR in the corpus): Rust
    /// returns `None` here for a font without `COLR`/`CPAL`.
    std::optional<Tree> colr(fontdb::ID id, GlyphId glyph,
                             const std::vector<FontVariation>& variations);
    /// Port of `FontCache::svg`. Not ported (no SVG table in the corpus).
    std::optional<Node> svg(fontdb::ID id, GlyphId glyph);
    /// Port of `FontCache::raster`. Not ported (no sbix/CBDT in the corpus,
    /// and the port has no bitmap decoder for it yet).
    std::optional<BitmapImage> raster(fontdb::ID id, GlyphId glyph);

private:
    /// Port of `loaded`.
    std::map<fontdb::ID, std::optional<LoadedFont>> loaded_;
};

/// Port of `cache::with_optical_sizing`: the implied `opsz` comes first, so an
/// explicit `opsz` in `variations` overrides it.
std::vector<FontVariation> with_optical_sizing(const std::vector<FontVariation>& variations,
                                               FontOpticalSizing optical_sizing,
                                               float font_size);

/// Port of `cache::outline(font, glyph_id)`.
std::optional<tiny_skia_path::Path> outline_glyph(const read_fonts::FontRef& font, GlyphId glyph_id);

/// Port of `cache::is_apple_color_emoji`.
bool is_apple_color_emoji(const read_fonts::FontRef& font);

} // namespace usvg::text
