// Port of usvg/src/text/mod.rs (the font resolver and `has_char`).

#include "text/mod.hpp"

#include "charmap.hpp"
#include "font.hpp"

#include "text/flatten.hpp"
#include "text/layout.hpp"

namespace usvg::text {

namespace {

/// Port of `FontStretch` -> `fontdb::Stretch`.
fontdb::Stretch to_fontdb_stretch(FontStretch stretch) {
    switch (stretch) {
        case FontStretch::UltraCondensed: return fontdb::Stretch::UltraCondensed;
        case FontStretch::ExtraCondensed: return fontdb::Stretch::ExtraCondensed;
        case FontStretch::Condensed: return fontdb::Stretch::Condensed;
        case FontStretch::SemiCondensed: return fontdb::Stretch::SemiCondensed;
        case FontStretch::Normal: return fontdb::Stretch::Normal;
        case FontStretch::SemiExpanded: return fontdb::Stretch::SemiExpanded;
        case FontStretch::Expanded: return fontdb::Stretch::Expanded;
        case FontStretch::ExtraExpanded: return fontdb::Stretch::ExtraExpanded;
        case FontStretch::UltraExpanded: return fontdb::Stretch::UltraExpanded;
    }
    return fontdb::Stretch::Normal;
}

/// Port of `FontStyle` -> `fontdb::Style`.
fontdb::Style to_fontdb_style(FontStyle style) {
    switch (style) {
        case FontStyle::Normal: return fontdb::Style::Normal;
        case FontStyle::Italic: return fontdb::Style::Italic;
        case FontStyle::Oblique: return fontdb::Style::Oblique;
    }
    return fontdb::Style::Normal;
}

/// Port of `FontFamily` -> `fontdb::Family`.
fontdb::Family to_fontdb_family(const svgtypes::FontFamily& family) {
    using Kind = svgtypes::FontFamilyKind;
    switch (family.kind) {
        case Kind::Serif: return fontdb::Family::serif();
        case Kind::SansSerif: return fontdb::Family::sans_serif();
        case Kind::Cursive: return fontdb::Family::cursive();
        case Kind::Fantasy: return fontdb::Family::fantasy();
        case Kind::Monospace: return fontdb::Family::monospace();
        case Kind::Named: return fontdb::Family{fontdb::Family::Kind::Name, family.name};
    }
    return fontdb::Family::serif();
}

} // namespace

FontSelectionFn FontResolver::default_font_selector() {
    return [](const Font& font, std::shared_ptr<fontdb::Database>& fontdb)
               -> std::optional<fontdb::ID> {
        std::vector<fontdb::Family> name_list;
        for (const auto& family : font.families) {
            name_list.push_back(to_fontdb_family(family));
        }
        // Use the default font as a fallback.
        name_list.push_back(fontdb::Family::serif());

        fontdb::Query query;
        query.families = name_list;
        query.weight = fontdb::Weight{font.weight};
        query.stretch = to_fontdb_stretch(font.stretch);
        query.style = to_fontdb_style(font.style);
        return fontdb->query(query);
    };
}

FallbackSelectionFn FontResolver::default_fallback_selector() {
    return [](uint32_t c, const std::vector<fontdb::ID>& exclude_fonts,
              std::shared_ptr<fontdb::Database>& fontdb) -> std::optional<fontdb::ID> {
        if (exclude_fonts.empty()) return std::nullopt;
        const fontdb::ID base_font_id = exclude_fonts[0];
        const fontdb::FaceInfo* base_face = fontdb->face(base_font_id);
        if (!base_face) return std::nullopt;

        // Iterate over the faces and check whether any of them supports `c`.
        for (const fontdb::FaceInfo* face : fontdb->faces()) {
            // Ignore fonts that were already used for shaping.
            bool excluded = false;
            for (auto id : exclude_fonts) {
                if (id == face->id) {
                    excluded = true;
                    break;
                }
            }
            if (excluded) continue;

            // Check that the new face has the same style.
            if (base_face->style != face->style && base_face->weight != face->weight &&
                base_face->stretch != face->stretch) {
                continue;
            }

            if (!has_char(*fontdb, face->id, c)) continue;

            return face->id;
        }
        return std::nullopt;
    };
}

FontResolver FontResolver::make_default() {
    FontResolver resolver;
    resolver.select_font = default_font_selector();
    resolver.select_fallback = default_fallback_selector();
    return resolver;
}

std::optional<bool> convert(Text& text, const FontResolver& resolver, FontCache& fonts) {
    auto laid_out = layout_text(text, resolver, fonts);
    if (!laid_out) return std::nullopt;

    text.layouted = std::make_shared<std::vector<Span>>(std::move(laid_out->first));
    text.bounding_box = laid_out->second.to_rect();

    const auto abs = laid_out->second.to_rect().transform(text.abs_transform);
    if (!abs) return std::nullopt;
    text.abs_bounding_box = *abs;

    auto flattened = flatten(text, fonts);
    if (!flattened) return std::nullopt;

    text.flattened = std::make_shared<Group>(std::move(flattened->first));
    text.stroke_bounding_box = flattened->second.to_rect();

    const auto abs_stroke = flattened->second.to_rect().transform(text.abs_transform);
    if (!abs_stroke) return std::nullopt;
    text.abs_stroke_bounding_box = *abs_stroke;

    return true;
}

bool has_char(const fontdb::Database& fontdb, fontdb::ID id, uint32_t c) {
    // Port of mod.rs `has_char`: "we just call `with_face_data` repeatedly so we
    // don't need to call `to_vec` for all fallback fonts". Rust passes the bytes
    // by reference inside the closure; using the by-value `with_face_data` here
    // copied the whole file on every lookup, and the fallback for an emoji is
    // NotoColorEmoji.ttf at 7 MB.
    bool found = false;
    fontdb.with_face_data_raw(
        id, [&](const std::vector<uint8_t>& data, uint32_t face_index) {
            const read_fonts::FontData font_data(data);
            const auto font = read_fonts::FontRef::from_index(font_data, face_index);
            if (!font) return;
            const auto charmap = skrifa::charmap::Charmap::new_(*font);
            found = charmap.map(c).has_value();
        });
    return found;
}

} // namespace usvg::text
