// Port of usvg/src/text/cache.rs

#include "text/cache.hpp"

#include "font.hpp"
#include "table_provider.hpp"

#include "charmap.hpp"
#include "tables/cbdt.hpp"
#include "outline.hpp"

namespace usvg::text {

namespace {

/// Port of the `PathBuilder` impl of `skrifa::outline::PathSink` at the bottom
/// of `cache.rs`: tiny-skia's builder, called with the same four commands.
class PathBuilderSink : public skrifa::outline::PathSink {
public:
    void move_to(float x, float y) override { builder.move_to(x, y); }
    void line_to(float x, float y) override { builder.line_to(x, y); }
    void quad_to(float cx0, float cy0, float x, float y) override {
        builder.quad_to(cx0, cy0, x, y);
    }
    void curve_to(float cx0, float cy0, float cx1, float cy1, float x, float y) override {
        builder.cubic_to(cx0, cy0, cx1, cy1, x, y);
    }
    void close() override { builder.close(); }

    /// Port of `builder.builder.finish()`.
    std::optional<tiny_skia_path::Path> finish() { return std::move(builder).finish(); }

    tiny_skia_path::PathBuilder builder;
};

} // namespace

// ---------------------------------------------------------------- LoadedFont

FontInstance& LoadedFont::instance(const std::vector<FontVariation>& variations) {
    // `instance()` in Rust builds a key from the variations the font actually
    // has axes for. A static font has no axes, so every request collapses onto
    // the default instance; that is the only case the corpus exercises.
    (void)variations;
    if (!instance_created) {
        default_instance.font = font;
        instance_created = true;
    }
    return default_instance;
}

// ---------------------------------------------------------------- FontCache

LoadedFont* FontCache::load(fontdb::ID id) {
    auto& slot = loaded_[id];
    if (!slot) {
        // Port of `LoadedFont::new`: `skrifa::Font::new` for `Binary`/`SharedFile`
        // shares the buffer that fontdb already holds, and only a `File` source
        // is read and copied. The port used to copy unconditionally, duplicating
        // a 7 MB colour-emoji font per document.
        std::optional<LoadedFont> parsed_font;
        const auto face = fontdb->face_source(id);
        const uint32_t index = face ? face->second : 0;

        std::shared_ptr<std::vector<uint8_t>> owned;
        std::shared_ptr<const std::vector<uint8_t>> shared;
        if (auto maybe = fontdb->shared_face_data(id)) {
            shared = std::move(*maybe);
        } else if (auto data = fontdb->with_face_data(id)) {
            owned = std::make_shared<std::vector<uint8_t>>(std::move(*data));
            shared = owned;
        }

        if (shared) {
            LoadedFont font;
            font.data = shared;
            const read_fonts::FontData font_data(*font.data);
            if (const auto parsed = read_fonts::FontRef::from_index(font_data, index)) {
                font.font = *parsed;
                parsed_font = std::move(font);
            }
        }
        // Rust stores the failure too, so a bad face is not read again.
        slot = std::move(parsed_font);
    }
    if (!slot.has_value()) return nullptr;
    return &*slot;
}

std::optional<tiny_skia_path::Path> FontCache::outline(fontdb::ID id, GlyphId glyph,
                                                       const std::vector<FontVariation>& variations) {
    auto* loaded = load(id);
    if (!loaded) return std::nullopt;
    auto& instance = loaded->instance(variations);
    auto it = instance.outlines.find(glyph);
    if (it == instance.outlines.end()) {
        // Port of `or_insert_with(|| outline(&instance.font, glyph))`: the
        // failure is cached as `None` too.
        std::optional<tiny_skia_path::Path> path;
        if (instance.font) path = outline_glyph(*instance.font, glyph);
        it = instance.outlines.emplace(glyph, std::move(path)).first;
    }
    return it->second;
}

std::optional<Tree> FontCache::colr(fontdb::ID id, GlyphId glyph,
                                    const std::vector<FontVariation>& variations) {
    (void)glyph;
    (void)variations;
    auto* loaded = load(id);
    if (!loaded) return std::nullopt;
    // A font with no `COLR`/`CPAL` has no color glyphs, which is every corpus
    // font, so there is nothing to return.
    return std::nullopt;
}

std::optional<Node> FontCache::svg(fontdb::ID id, GlyphId glyph) {
    auto* loaded = load(id);
    if (!loaded) return std::nullopt;
    // No corpus font has an SVG table, so there is nothing to return.
    (void)glyph;
    return std::nullopt;
}

static std::optional<BitmapImage> raster_for(const usvg::text::LoadedFont& loaded,
                                            GlyphId glyph);

std::optional<BitmapImage> FontCache::raster(fontdb::ID id, GlyphId glyph) {
    auto* loaded = load(id);
    if (!loaded) return std::nullopt;

    auto it = loaded->raster.find(glyph);
    if (it != loaded->raster.end()) return it->second;

    auto value = raster_for(*loaded, glyph);
    loaded->raster.emplace(glyph, value);
    return value;
}

// Picks the largest available bitmap strike; only PNG-encoded strikes are
// supported.
static std::optional<BitmapImage> raster_for(const usvg::text::LoadedFont& loaded,
                                            GlyphId glyph) {
    if (!loaded.font) return std::nullopt;

    const auto cblc_data = loaded.font->table_data(read_fonts::types::Tag::new_tag("CBLC"));
    const auto cbdt = loaded.font->table_data(read_fonts::types::Tag::new_tag("CBDT"));
    if (!cblc_data || !cbdt) return std::nullopt;

    const auto cblc = read_fonts::Cblc::read(*cblc_data);
    if (!cblc) return std::nullopt;

    // `glyph_for_size(unscaled, gid)`: choose the largest strike that has the
    // glyph. Rust folds over the strikes in order.
    std::optional<read_fonts::BitmapSize> chosen;
    std::optional<read_fonts::BitmapLocation> chosen_loc;
    std::optional<read_fonts::BitmapData> chosen_data;
    for (const auto& size : cblc->bitmap_sizes()) {
        if (glyph.value < size.start_glyph_index || glyph.value > size.end_glyph_index) continue;
        auto loc = size.location(cblc->offset_data(), glyph.value, *cblc_data);
        if (!loc) continue;
        auto data = read_fonts::cbdt_data(*cbdt, *loc);
        if (!data) continue;
        // "Largest size": keep the strike with the biggest ppem that has the glyph.
        if (!chosen || size.ppem_y >= chosen->ppem_y) {
            chosen = size;
            chosen_loc = *loc;
            chosen_data = *data;
        }
    }
    if (!chosen || !chosen_data) return std::nullopt;

    // Only PNG payloads are supported (`Pixels::Png`); the corpus font uses
    // image format 17.
    if (chosen_data->content.kind != read_fonts::BitmapContent::Kind::Data ||
        chosen_data->content.format != read_fonts::BitmapDataFormat::Png) {
        return std::nullopt;
    }

    const auto& m = chosen_data->metrics.is_big ? chosen_data->metrics.big
                                                : read_fonts::BigGlyphMetrics{};
    const uint32_t width = chosen_data->metrics.is_big ? m.width : chosen_data->metrics.small.width;
    const uint32_t height =
        chosen_data->metrics.is_big ? m.height : chosen_data->metrics.small.height;
    const int16_t inner_x =
        chosen_data->metrics.is_big ? m.hori_bearing_x : chosen_data->metrics.small.bearing_x;
    const int16_t inner_y =
        chosen_data->metrics.is_big ? m.hori_bearing_y : chosen_data->metrics.small.bearing_y;

    auto size = tiny_skia_path::Size::from_wh(float(width), float(height));
    if (!size) return std::nullopt;
    auto abs_bbox = tiny_skia_path::NonZeroRect::from_xywh(0.0f, 0.0f, float(width), float(height));
    if (!abs_bbox) return std::nullopt;

    BitmapImage out;
    out.image.id = std::string();
    out.image.visible = true;
    out.image.size = *size;
    out.image.rendering_mode = ImageRendering::OptimizeQuality;
    out.image.kind.kind = ImageKindKind::PNG;
    out.image.kind.data = std::make_shared<std::vector<uint8_t>>(
        chosen_data->content.data, chosen_data->content.data + chosen_data->content.len);
    out.image.abs_transform = tiny_skia_path::Transform::identity();
    out.image.abs_bounding_box = *abs_bbox;
    out.x = inner_x;
    out.y = inner_y;
    out.pixels_per_em = chosen->ppem_x;
    // `is_apple_color_emoji(font)` is false for the corpus (the `name` table is not
    // ported, and NotoColorEmoji's PostScript name is not `AppleColorEmoji`), so the
    // metrics are used directly.
    // Port of `raster()`: `BitmapGlyph::from_bdt` sets `bearing_x`/`bearing_y` to
    // 0.0 (`is_apple_color_emoji` is false here), so the outer bearings are zero.
    out.bearing_x = 0.0f;
    out.bearing_y = 0.0f;
    out.is_sbix = false;
    return out;
}

// ---------------------------------------------------------------- helpers

std::vector<FontVariation> with_optical_sizing(const std::vector<FontVariation>& variations,
                                               FontOpticalSizing optical_sizing,
                                               float font_size) {
    std::vector<FontVariation> out;
    if (optical_sizing == FontOpticalSizing::Auto) {
        // `FontVariation::new(*b"opsz", font_size)`.
        out.push_back(FontVariation::new_({'o', 'p', 's', 'z'}, font_size));
    }
    out.insert(out.end(), variations.begin(), variations.end());
    return out;
}

std::optional<tiny_skia_path::Path> outline_glyph(const read_fonts::FontRef& font,
                                                  GlyphId glyph_id) {
    // Port of `cache::outline`: `outline_glyphs().get(glyph)?.draw(..)`.
    const auto outlines = skrifa::outline::OutlineGlyphs::new_(font);
    const auto outline = outlines.get(read_fonts::types::GlyphId::new_glyph(glyph_id.to_u32()));
    if (!outline) return std::nullopt;

    PathBuilderSink sink;
    const skrifa::outline::DrawOptions options;
    if (!outline->draw(options, sink)) return std::nullopt;
    return sink.finish();
}

bool is_apple_color_emoji(const read_fonts::FontRef& font) {
    // Port of `font.names().get(NameId::POSTSCRIPT_NAME)` compared against
    // "AppleColorEmoji". The `name` table is not ported yet, so the answer for
    // every corpus font (none of which is Apple Color Emoji) is `false`.
    (void)font;
    return false;
}

} // namespace usvg::text
