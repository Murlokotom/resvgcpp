// Port of usvg/src/text/layout.rs (types and the metric/baseline surface).

#include "text/layout.hpp"

#include <cmath>

#include "model/metrics.hpp"
#include "model/style.hpp"
#include "table_provider.hpp"
#include "text/cache.hpp"
#include "text/mod.hpp"

#include "harfrust/src/lib.hpp"

#include "lib.hpp"
#include "tiny-skia-path/src/transform.hpp"
#include "unicode-bidi/src/lib.hpp"
#include "unicode-script/src/lib.hpp"
#include "unicode-vo/src/lib.hpp"

#include "kurbo/src/lib.hpp"
#include "path.hpp"

namespace usvg::text {

namespace {

/// Port of `resolve_baseline_shift`.
float resolve_baseline_shift_inner(const TextSpan& span, const ResolvedFont& font) {
    float shift = 0.0f;
    for (auto it = span.baseline_shift.rbegin(); it != span.baseline_shift.rend(); ++it) {
        switch (it->kind) {
            case BaselineShift::Kind::Baseline: break;
            case BaselineShift::Kind::Subscript:
                shift -= font.subscript_offset_at(span.font_size.get());
                break;
            case BaselineShift::Kind::Superscript:
                shift += font.superscript_offset_at(span.font_size.get());
                break;
            case BaselineShift::Kind::Number: shift += it->number; break;
        }
    }
    return shift;
}

/// Port of `ByteIndex::char_from`: the character starting at `index`.
uint32_t codepoint_at(std::string_view text, size_t index) {
    if (index >= text.size()) return 0;
    const auto c = static_cast<uint8_t>(text[index]);
    if (c < 0x80) return c;
    if ((c >> 5) == 0x6 && index + 1 < text.size()) {
        return uint32_t(c & 0x1F) << 6 | uint32_t(static_cast<uint8_t>(text[index + 1]) & 0x3F);
    }
    if ((c >> 4) == 0xE && index + 2 < text.size()) {
        return uint32_t(c & 0x0F) << 12 |
               uint32_t(static_cast<uint8_t>(text[index + 1]) & 0x3F) << 6 |
               uint32_t(static_cast<uint8_t>(text[index + 2]) & 0x3F);
    }
    if (index + 3 < text.size()) {
        return uint32_t(c & 0x07) << 18 |
               uint32_t(static_cast<uint8_t>(text[index + 1]) & 0x3F) << 12 |
               uint32_t(static_cast<uint8_t>(text[index + 2]) & 0x3F) << 6 |
               uint32_t(static_cast<uint8_t>(text[index + 3]) & 0x3F);
    }
    return 0;
}

/// Port of `str::chars().count()`.
size_t codepoint_count(std::string_view text) {
    size_t count = 0;
    for (size_t i = 0; i < text.size(); ++count) {
        const auto c = static_cast<uint8_t>(text[i]);
        i += c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    }
    return count;
}

/// Port of `u16::try_from(x).ok().and_then(NonZeroU16::new)` for a rounded f32.
std::optional<uint16_t> nonzero_u16_from_round(float value) {
    const float rounded = std::round(value);
    if (!(rounded >= 0.0f)) return std::nullopt;
    if (rounded > 65535.0f) return std::nullopt;
    const auto v = uint16_t(rounded);
    if (v == 0) return std::nullopt;
    return v;
}

} // namespace

size_t ByteIndex::code_point_at(std::string_view text) const {
    // Number of bytes in `text` before the first occurrence of `end_byte`.
    size_t count = 0;
    for (size_t i = 0; i < text.size();) {
        if (i == value_) return count;
        const auto c = static_cast<uint8_t>(text[i]);
        i += c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
        count += 1;
    }
    return count;
}

float ResolvedFont::dominant_baseline_shift(DominantBaseline baseline, float font_size) const {
    // Port of the mapping table in `dominant_baseline_shift`.
    AlignmentBaseline alignment = AlignmentBaseline::Auto;
    switch (baseline) {
        case DominantBaseline::Auto:
        case DominantBaseline::UseScript:  // unsupported
        case DominantBaseline::NoChange:   // already resolved
        case DominantBaseline::ResetSize:  // unsupported
            alignment = AlignmentBaseline::Auto;
            break;
        case DominantBaseline::Ideographic: alignment = AlignmentBaseline::Ideographic; break;
        case DominantBaseline::Alphabetic: alignment = AlignmentBaseline::Alphabetic; break;
        case DominantBaseline::Hanging: alignment = AlignmentBaseline::Hanging; break;
        case DominantBaseline::Mathematical: alignment = AlignmentBaseline::Mathematical; break;
        case DominantBaseline::Central: alignment = AlignmentBaseline::Central; break;
        case DominantBaseline::Middle: alignment = AlignmentBaseline::Middle; break;
        case DominantBaseline::TextAfterEdge: alignment = AlignmentBaseline::TextAfterEdge; break;
        case DominantBaseline::TextBeforeEdge:
            alignment = AlignmentBaseline::TextBeforeEdge;
            break;
    }
    return alignment_baseline_shift(alignment, font_size);
}

float ResolvedFont::alignment_baseline_shift(AlignmentBaseline alignment,
                                             float font_size) const {
    // Hardcoded values, matching Chrome (see the Rust comment block).
    switch (alignment) {
        case AlignmentBaseline::Auto:
        case AlignmentBaseline::Baseline: return 0.0f;
        case AlignmentBaseline::BeforeEdge:
        case AlignmentBaseline::TextBeforeEdge: return ascent_at(font_size);
        case AlignmentBaseline::Middle: return x_height_at(font_size) * 0.5f;
        case AlignmentBaseline::Central: return ascent_at(font_size) - height(font_size) * 0.5f;
        case AlignmentBaseline::AfterEdge:
        case AlignmentBaseline::TextAfterEdge: return descent_at(font_size);
        case AlignmentBaseline::Ideographic: return descent_at(font_size);
        case AlignmentBaseline::Alphabetic: return 0.0f;
        case AlignmentBaseline::Hanging: return ascent_at(font_size) * 0.8f;
        case AlignmentBaseline::Mathematical: return ascent_at(font_size) * 0.5f;
    }
    return 0.0f;
}

std::optional<ResolvedFont> resolve_font(fontdb::ID id,
                                         const std::vector<FontVariation>& variations,
                                         FontCache& fonts) {
    LoadedFont* loaded = fonts.load(id);
    if (!loaded) return std::nullopt;
    FontInstance& instance = loaded->instance(variations);
    if (!instance.font) return std::nullopt;
    const read_fonts::FontRef& font = *instance.font;

    const auto metrics = read_fonts::model::Metrics::from_sfnt(font);

    // Reject fonts with an out-of-range unitsPerEm, like `ttf-parser` did.
    if (metrics.raw_units_per_em < 16 || metrics.raw_units_per_em > 16384) {
        return std::nullopt;
    }
    const uint16_t units_per_em = metrics.raw_units_per_em;
    if (units_per_em == 0) return std::nullopt;

    const read_fonts::model::LineBoxF48 line =
        metrics.h_line().value_or(read_fonts::model::LineBoxF48{});
    const float ascent = line.ascender.to_f32();
    const float descent = line.descender.to_f32();

    std::optional<uint16_t> x_height;
    if (metrics.x_height) {
        const float x = metrics.x_height->to_f32();
        if (x > 0.0f) x_height = nonzero_u16_from_round(x);
    }
    if (!x_height) {
        // If not set - fall back to height * 45%, which is what Firefox uses.
        x_height = nonzero_u16_from_round((ascent - descent) * 0.45f);
        if (!x_height) return std::nullopt;
    }

    const auto style_metrics = read_fonts::model::StyleMetrics::from_sfnt(font);

    int16_t line_through_position;
    if (style_metrics.strike_through) {
        line_through_position = int16_t(std::round(style_metrics.strike_through->position.to_f32()));
    } else {
        line_through_position = int16_t(x_height.value() / 2);
    }

    int16_t underline_position;
    uint16_t underline_thickness;
    if (style_metrics.underline) {
        uint16_t thickness = nonzero_u16_from_round(
                                 style_metrics.underline->thickness.to_f32())
                                 .value_or(uint16_t(units_per_em / 12));
        if (thickness == 0) thickness = 1;
        underline_thickness = thickness;
        underline_position = int16_t(std::round(style_metrics.underline->position.to_f32()));
    } else {
        underline_position = int16_t(-(int32_t(units_per_em) / 9));
        underline_thickness = uint16_t(units_per_em / 12);
    }

    // The CSS Inline 3 defaults: one fifth of the font size for `sub`, one third
    // for `super`.
    int16_t subscript_offset;
    if (style_metrics.subscript) {
        subscript_offset = int16_t(std::round(style_metrics.subscript->y_offset.to_f32()));
    } else {
        subscript_offset = int16_t(std::round(float(units_per_em) / 5.0f));
    }
    int16_t superscript_offset;
    if (style_metrics.superscript) {
        superscript_offset = int16_t(std::round(style_metrics.superscript->y_offset.to_f32()));
    } else {
        superscript_offset = int16_t(std::round(float(units_per_em) / 3.0f));
    }

    ResolvedFont resolved;
    resolved.id = id;
    resolved.units_per_em = units_per_em;
    resolved.ascent = int16_t(std::round(ascent));
    resolved.descent = int16_t(std::round(descent));
    resolved.x_height = *x_height;
    resolved.underline_position = underline_position;
    resolved.underline_thickness = underline_thickness;
    resolved.line_through_position = line_through_position;
    resolved.subscript_offset = subscript_offset;
    resolved.superscript_offset = superscript_offset;
    return resolved;
}

// ---------------------------------------------------------------- shaping

std::optional<std::vector<Glyph>> shape_text_with_font(
    std::string_view text, std::shared_ptr<ResolvedFont> font, bool small_caps, bool apply_kerning,
    const std::vector<FontVariation>& variations, FontCache& fonts) {
    // `fonts.load(font.id)?.instance(variations)`; the port's `instance` always
    // resolves to the face's default instance, matching a static font.
    LoadedFont* loaded = fonts.load(font->id);
    if (!loaded) return std::nullopt;
    FontInstance& instance = loaded->instance(variations);

    const unicode_bidi::BidiInfo bidi_info =
        unicode_bidi::BidiInfo::new_(text, unicode_bidi::Level::ltr());
    if (bidi_info.paragraphs().empty()) return std::vector<Glyph>{};
    const unicode_bidi::ParagraphInfo& paragraph = bidi_info.paragraphs()[0];
    const size_t line_start = paragraph.start;
    const size_t line_end = paragraph.end;

    std::vector<unicode_bidi::Level> levels;
    std::vector<unicode_bidi::LevelRun> runs;
    bidi_info.visual_runs(paragraph, line_start, line_end, levels, runs);

    // `ShaperFont::new(hr_font)`: HarfBuzz over the cached face bytes at upem.
    if (!loaded->font) return std::nullopt;
    const auto& face_bytes = *loaded->data;
    harfrust::Font hf_font;
    hf_font.data = &face_bytes;
    hf_font.index = 0;
    harfrust::ShaperFont shaper(hf_font);

    std::vector<harfrust::Feature> features;
    if (small_caps) {
        features.push_back(harfrust::Feature::new_(harfrust::tag_from_bytes('s', 'm', 'c', 'p'), 1));
    }
    if (!apply_kerning) {
        features.push_back(harfrust::Feature::new_(harfrust::tag_from_bytes('k', 'e', 'r', 'n'), 0));
    }

    std::vector<Glyph> glyphs;
    for (const auto& run : runs) {
        const std::string_view sub_text = text.substr(run.first, run.second - run.first);
        if (sub_text.empty()) continue;

        const bool ltr = levels[run.first].is_ltr();
        const harfrust::Direction direction = ltr ? harfrust::Direction::LeftToRight
                                                  : harfrust::Direction::RightToLeft;

        harfrust::Buffer buffer;
        buffer.push_str(sub_text);
        buffer.set_direction(direction);
        // The TODO in Rust: no explicit language.
        buffer.guess_segment_properties();

        // The plan cache: HarfBuzz keeps its own internal plan cache, so the
        // port only has to pass the same features. `instance.plans` would hold
        // the `harfrust::ShapePlan`s; here the key/plan machinery is a no-op that
        // exists so the call shape matches.
        const auto opts = harfrust::ShapeOptions::new_().set_features(&features);
        if (harfrust::shape(shaper, buffer, opts) != harfrust::ShapeError::None) {
            return std::nullopt;
        }

        const auto positions = buffer.glyph_positions();
        const auto infos = buffer.glyph_infos();
        for (size_t i = 0; i < buffer.len(); ++i) {
            const auto& pos = positions[i];
            const auto& info = infos[i];
            const size_t idx = run.first + info.cluster;

            const size_t start = info.cluster;
            // `end` is the next (or previous, for RTL) cluster, or the run end.
            size_t end = sub_text.size();
            if (ltr) {
                if (i + 1 < infos.size()) end = infos[i + 1].cluster;
            } else {
                if (i >= 1) end = infos[i - 1].cluster;
            }

            Glyph glyph;
            glyph.byte_idx = ByteIndex::new_(idx);
            glyph.cluster_len = end > start ? end - start : 0;  // TODO: can fail?
            glyph.text = std::string(sub_text.substr(start, glyph.cluster_len));
            glyph.id = GlyphId{info.glyph_id};
            glyph.dx = pos.x_offset;
            glyph.dy = pos.y_offset;
            glyph.width = pos.x_advance;
            glyph.font = font;
            glyphs.push_back(std::move(glyph));
        }
    }
    (void)instance;
    return glyphs;
}

std::vector<Glyph> shape_text(std::string_view text, std::shared_ptr<ResolvedFont> font,
                              bool small_caps, bool apply_kerning,
                              const std::vector<FontVariation>& variations, float font_size,
                              FontOpticalSizing font_optical_sizing,
                              const FontResolver& resolver, FontCache& fonts) {
    const std::vector<FontVariation> shaping_variations =
        with_optical_sizing(variations, font_optical_sizing, font_size);

    std::vector<Glyph> glyphs =
        shape_text_with_font(text, font, small_caps, apply_kerning, shaping_variations, fonts)
            .value_or(std::vector<Glyph>{});

    // Remember every font used for shaping.
    std::vector<fontdb::ID> used_fonts{font->id};

    // Loop until all glyphs resolve or no fonts are left.
    while (true) {
        std::optional<uint32_t> missing;
        for (const auto& glyph : glyphs) {
            if (glyph.is_missing()) {
                missing = uint32_t(glyph.byte_idx.code_point_at(text));
                // Rust takes `char_from(text)`, the character itself.
                const size_t at = glyph.byte_idx.value();
                if (at < text.size()) {
                    const auto c = static_cast<uint8_t>(text[at]);
                    uint32_t cp = c;
                    if ((c >> 5) == 0x6) {
                        cp = uint32_t(c & 0x1F) << 6 |
                             uint32_t(static_cast<uint8_t>(text[at + 1]) & 0x3F);
                    } else if ((c >> 4) == 0xE) {
                        cp = uint32_t(c & 0x0F) << 12 |
                             uint32_t(static_cast<uint8_t>(text[at + 1]) & 0x3F) << 6 |
                             uint32_t(static_cast<uint8_t>(text[at + 2]) & 0x3F);
                    } else if ((c >> 3) == 0x1E) {
                        cp = uint32_t(c & 0x07) << 18 |
                             uint32_t(static_cast<uint8_t>(text[at + 1]) & 0x3F) << 12 |
                             uint32_t(static_cast<uint8_t>(text[at + 2]) & 0x3F) << 6 |
                             uint32_t(static_cast<uint8_t>(text[at + 3]) & 0x3F);
                    }
                    missing = cp;
                }
                break;
            }
        }

        if (!missing) break;

        auto db = fonts.fontdb;
        const auto fallback_id = resolver.select_fallback(*missing, used_fonts, db);
        fonts.fontdb = db;
        if (!fallback_id) break;
        const auto fallback_font = resolve_font(*fallback_id, variations, fonts);
        if (!fallback_font) break;
        auto fallback = std::make_shared<ResolvedFont>(*fallback_font);

        // Shape again with the new font.
        std::vector<Glyph> fallback_glyphs =
            shape_text_with_font(text, fallback, small_caps, apply_kerning, shaping_variations,
                                 fonts)
                .value_or(std::vector<Glyph>{});

        bool all_matched = true;
        for (const auto& g : fallback_glyphs) {
            if (g.is_missing()) {
                all_matched = false;
                break;
            }
        }
        if (all_matched) {
            // Replace everything when the fallback matched all of it.
            glyphs = std::move(fallback_glyphs);
            break;
        }

        // Rust assumes the glyph count is stable across fonts. It is not, but it
        // is good enough there and here.
        if (glyphs.size() != fallback_glyphs.size()) break;

        // Copy the newly resolved glyphs one by one.
        for (size_t i = 0; i < glyphs.size(); ++i) {
            if (glyphs[i].is_missing() && !fallback_glyphs[i].is_missing()) {
                glyphs[i] = fallback_glyphs[i];
            }
        }

        used_fonts.push_back(fallback->id);
    }

    return glyphs;
}

// ---------------------------------------------------------------- clusters

tiny_skia_path::Transform PositionedGlyph::transform() const {
    // `span_ts.pre_concat(cluster_ts).pre_concat(scale(sx, sx)).pre_concat(glyph_ts)`
    const float sx = units_per_em ? font_size / float(units_per_em) : 0.0f;
    return span_ts.pre_concat(cluster_ts)
        .pre_concat(tiny_skia_path::Transform::from_scale(sx, sx))
        .pre_concat(glyph_ts);
}

tiny_skia_path::Transform PositionedGlyph::outline_transform() const {
    // Outlines are mirrored by default.
    return transform().pre_concat(tiny_skia_path::Transform::from_scale(1.0f, -1.0f));
}

std::optional<std::pair<std::pair<size_t, size_t>, ByteIndex>> GlyphClusters::next() {
    const auto& d = *data;
    if (idx == d.size()) return std::nullopt;
    const size_t start = idx;
    const ByteIndex cluster = d[idx].byte_idx;
    for (size_t i = idx; i < d.size(); ++i) {
        if (d[i].byte_idx != cluster) break;
        idx += 1;
    }
    return std::make_pair(std::make_pair(start, idx), cluster);
}

bool script_supports_letter_spacing(unicode_script::Script script) {
    using unicode_script::Script;
    switch (script) {
        case Script::Arabic:
        case Script::Syriac:
        case Script::Nko:
        case Script::Manichaean:
        case Script::Psalter_Pahlavi:
        case Script::Mandaic:
        case Script::Mongolian:
        case Script::Phags_Pa:
        case Script::Devanagari:
        case Script::Bengali:
        case Script::Gurmukhi:
        case Script::Modi:
        case Script::Sharada:
        case Script::Syloti_Nagri:
        case Script::Tirhuta:
        case Script::Ogham:
            return false;
        default:
            return true;
    }
}

GlyphCluster form_glyph_clusters(const std::vector<Glyph>& glyphs, std::string_view text,
                                 float font_size) {
    float x = 0.0f;
    float width = 0.0f;
    float advance = 0.0f;
    std::vector<PositionedGlyph> positioned_glyphs;

    for (const auto& glyph : glyphs) {
        const float sx = glyph.font->scale(font_size);

        // The first glyph has an offset from 0x0, later ones from the "current
        // position", so the running `x` is kept.
        const auto ts = tiny_skia_path::Transform::from_translate(x + float(glyph.dx),
                                                                  -float(glyph.dy));
        PositionedGlyph pg;
        pg.glyph_ts = ts;
        pg.units_per_em = glyph.font->units_per_em;
        pg.font_size = font_size;
        pg.font = glyph.font->id;
        pg.text = glyph.text;
        pg.id = glyph.id;
        positioned_glyphs.push_back(std::move(pg));

        x += float(glyph.width);
        const float glyph_width = float(glyph.width) * sx;
        advance += glyph_width;
        if (glyph_width > width) width = glyph_width;
    }

    GlyphCluster cluster;
    cluster.byte_idx = glyphs[0].byte_idx;
    cluster.codepoint = codepoint_at(text, cluster.byte_idx.value());
    cluster.width = width;
    cluster.advance = advance;
    cluster.text_length_spacing = 0.0f;
    cluster.ascent = glyphs[0].font->ascent_at(font_size);
    cluster.descent = glyphs[0].font->descent_at(font_size);
    cluster.has_relative_shift = false;
    cluster.glyphs = std::move(positioned_glyphs);
    cluster.visible = true;
    return cluster;
}

// ---------------------------------------------------------------- chunk

std::vector<GlyphCluster> process_chunk(const TextChunk& chunk, const FontResolver& resolver,
                                        FontCache& fonts) {
    // Glyph splitting can assign several glyphs to the same text index; the set
    // of already-overwritten positions keeps that from happening twice.
    std::vector<size_t> positions;
    std::vector<Glyph> glyphs;

    for (const auto& span : chunk.spans) {
        auto it = fonts.resolved.find(span.font);
        if (it == fonts.resolved.end()) continue;
        auto font = it->second;
        auto resolved = std::static_pointer_cast<ResolvedFont>(font);
        if (!resolved) continue;

        std::vector<Glyph> tmp_glyphs =
            shape_text(chunk.text, resolved, span.small_caps, span.apply_kerning,
                       span.font.variations, span.font_size.get(), span.font_optical_sizing,
                       resolver, fonts);

        // The first run is the base.
        if (glyphs.empty()) {
            glyphs = std::move(tmp_glyphs);
            continue;
        }

        positions.clear();

        // Rust walks `tmp_glyphs` with an explicit iterator, because the
        // "new font has more glyphs" branch consumes extra glyphs from it.
        size_t gi = 0;
        while (gi < tmp_glyphs.size()) {
            const Glyph new_glyph = tmp_glyphs[gi];
            ++gi;
            if (!span_contains(span, new_glyph.byte_idx)) continue;

            std::optional<size_t> found;
            for (size_t i = 0; i < glyphs.size(); ++i) {
                if (!(glyphs[i].byte_idx == new_glyph.byte_idx)) continue;
                bool used = false;
                for (size_t p : positions) {
                    if (p == i) {
                        used = true;
                        break;
                    }
                }
                if (!used) {
                    found = i;
                    break;
                }
            }
            if (!found) continue;
            const size_t idx = *found;
            positions.push_back(idx);

            const size_t prev_cluster_len = glyphs[idx].cluster_len;
            if (prev_cluster_len < new_glyph.cluster_len) {
                // The new font uses fewer glyphs for this cluster: drop the rest.
                for (size_t k = 1; k < new_glyph.cluster_len; ++k) {
                    if (idx + 1 < glyphs.size()) glyphs.erase(glyphs.begin() + ptrdiff_t(idx + 1));
                }
            } else if (prev_cluster_len > new_glyph.cluster_len) {
                // The new font uses more glyphs: insert the extra ones after this.
                for (size_t j = 1; j < prev_cluster_len; ++j) {
                    if (gi < tmp_glyphs.size()) {
                        glyphs.insert(glyphs.begin() + ptrdiff_t(idx + j), tmp_glyphs[gi]);
                        ++gi;
                    }
                }
            }

            glyphs[idx] = new_glyph;
        }
    }

    // Convert glyphs to clusters.
    std::vector<GlyphCluster> clusters;
    GlyphClusters gc(glyphs);
    while (auto next = gc.next()) {
        const auto& range = next->first;
        const ByteIndex byte_idx = next->second;
        if (const TextSpan* span = chunk_span_at(chunk, byte_idx)) {
            std::vector<Glyph> sub(glyphs.begin() + ptrdiff_t(range.first),
                                   glyphs.begin() + ptrdiff_t(range.second));
            clusters.push_back(form_glyph_clusters(sub, chunk.text, span->font_size.get()));
        }
    }
    return clusters;
}

// ---------------------------------------------------------------- passes

void apply_writing_mode(WritingMode writing_mode, std::vector<GlyphCluster>& clusters) {
    if (writing_mode != WritingMode::TopToBottom) return;
    for (auto& cluster : clusters) {
        const auto orientation = unicode_vo::char_orientation(cluster.codepoint);
        if (orientation == unicode_vo::Orientation::Upright) {
            auto ts = tiny_skia_path::Transform::identity();
            ts = ts.pre_translate(0.0f, (cluster.ascent + cluster.descent) / 2.0f);
            ts = ts.pre_rotate_at(-90.0f, cluster.width / 2.0f,
                                  -(cluster.ascent + cluster.descent) / 2.0f);
            cluster.path_transform = ts;
            cluster.ascent = cluster.width / 2.0f;
            cluster.descent = -cluster.width / 2.0f;
        } else {
            cluster.transform = cluster.transform.pre_translate(
                0.0f, (cluster.ascent + cluster.descent) / 2.0f);
        }
    }
}

void apply_letter_spacing(const TextChunk& chunk, std::vector<GlyphCluster>& clusters) {
    bool any = false;
    for (const auto& span : chunk.spans) {
        if (!approx_zero_ulps(span.letter_spacing, 4)) {
            any = true;
            break;
        }
    }
    if (!any) return;

    const size_t num_clusters = clusters.size();
    for (size_t i = 0; i < clusters.size(); ++i) {
        auto& cluster = clusters[i];
        const auto script = unicode_script::script(cluster.codepoint);
        if (!script_supports_letter_spacing(script)) continue;
        const TextSpan* span = chunk_span_at(chunk, cluster.byte_idx);
        if (!span) continue;
        // A space after the last cluster is ignored.
        if (i != num_clusters - 1) cluster.advance += span->letter_spacing;
        if (!is_valid_length_f32(cluster.advance)) {
            cluster.width = 0.0f;
            cluster.advance = 0.0f;
            cluster.glyphs.clear();
        }
    }
}

void apply_word_spacing(const TextChunk& chunk, std::vector<GlyphCluster>& clusters) {
    bool any = false;
    for (const auto& span : chunk.spans) {
        if (!approx_zero_ulps(span.word_spacing, 4)) {
            any = true;
            break;
        }
    }
    if (!any) return;

    for (auto& cluster : clusters) {
        if (!is_word_separator_characters(cluster.codepoint)) continue;
        if (const TextSpan* span = chunk_span_at(chunk, cluster.byte_idx)) {
            cluster.advance += span->word_spacing;
        }
    }
}

void apply_length_adjust(const TextChunk& chunk, std::vector<GlyphCluster>& clusters) {
    const bool is_horizontal = chunk.text_flow.kind == TextFlow::Kind::Linear;

    for (const auto& span : chunk.spans) {
        if (!span.text_length) continue;
        const float target_width = *span.text_length;

        float width = 0.0f;
        std::vector<size_t> cluster_indexes;
        for (size_t i = span.start; i < span.end; ++i) {
            for (size_t k = 0; k < clusters.size(); ++k) {
                if (clusters[k].byte_idx.value() == i) {
                    cluster_indexes.push_back(k);
                    break;
                }
            }
        }
        std::sort(cluster_indexes.begin(), cluster_indexes.end());
        cluster_indexes.erase(std::unique(cluster_indexes.begin(), cluster_indexes.end()),
                              cluster_indexes.end());

        for (size_t i : cluster_indexes) width += clusters[i].width;

        if (cluster_indexes.empty()) continue;

        if (span.length_adjust == LengthAdjust::Spacing) {
            const float factor = cluster_indexes.size() > 1
                                     ? (target_width - width) / float(cluster_indexes.size() - 1)
                                     : 0.0f;
            for (size_t i : cluster_indexes) {
                clusters[i].advance = clusters[i].width + factor;
                clusters[i].text_length_spacing = factor;
            }
        } else {
            const float factor = target_width / width;
            if (factor < 0.001f) continue;
            for (size_t i : cluster_indexes) {
                clusters[i].transform = clusters[i].transform.pre_scale(factor, 1.0f);
                if (!is_horizontal) {
                    clusters[i].advance *= factor;
                    clusters[i].width *= factor;
                }
            }
        }
    }
}

std::optional<std::pair<std::vector<GlyphCluster>, BBox>> convert_span(
    const TextSpan& span, const std::vector<GlyphCluster>& clusters,
    tiny_skia_path::Transform text_ts) {
    std::vector<GlyphCluster> span_clusters;
    tiny_skia_path::PathBuilder bboxes_builder;

    for (const auto& cluster : clusters) {
        if (!cluster.visible) continue;
        if (span_contains(span, cluster.byte_idx)) span_clusters.push_back(cluster);

        float advance = cluster.advance;
        if (advance <= 0.0f) advance = 1.0f;

        // The text bbox comes from the font metrics, not the glyph outlines.
        if (const auto r = tiny_skia_path::NonZeroRect::from_xywh(0.0f, -cluster.ascent, advance,
                                                                 cluster.height())) {
            if (const auto transformed = r->to_rect().transform(cluster.cluster_transform())) {
                bboxes_builder.push_rect(*transformed);
            }
        }
    }

    auto bboxes = std::move(bboxes_builder).finish();
    if (!bboxes) return std::nullopt;
    const auto transformed = bboxes->transform(text_ts);
    if (!transformed) return std::nullopt;
    const auto tight = transformed->compute_tight_bounds();
    if (!tight) return std::nullopt;
    // Rust's `Rect::to_non_zero_rect`.
    const auto nzr = tiny_skia_path::NonZeroRect::from_ltrb(tight->left(), tight->top(),
                                                           tight->right(), tight->bottom());
    if (!nzr) return std::nullopt;

    BBox bbox(*nzr);
    return std::make_pair(std::move(span_clusters), bbox);
}

// ---------------------------------------------------------------- positions

// ---------------------------------------------------------------- layout_text

std::optional<std::pair<std::vector<Span>, tiny_skia_path::NonZeroRect>> layout_text(
    const Text& text_node, const FontResolver& resolver, FontCache& fonts) {
    // Resolve a font for every span that does not have one yet.
    for (const auto& chunk : text_node.chunks) {
        for (const auto& span : chunk.spans) {
            if (fonts.resolved.find(span.font) != fonts.resolved.end()) continue;
            auto db = fonts.fontdb;
            const auto id = resolver.select_font(span.font, db);
            fonts.fontdb = db;
            if (!id) continue;
            if (auto font = resolve_font(*id, span.font.variations, fonts)) {
                fonts.resolved[span.font] = std::make_shared<ResolvedFont>(*font);
            }
        }
    }

    std::vector<Span> spans;
    size_t char_offset = 0;
    float last_x = 0.0f;
    float last_y = 0.0f;
    BBox bbox;

    for (const auto& chunk : text_node.chunks) {
        float x = 0.0f;
        float y = 0.0f;
        if (chunk.text_flow.kind == TextFlow::Kind::Linear) {
            x = chunk.x.value_or(last_x);
            y = chunk.y.value_or(last_y);
        }

        auto clusters = process_chunk(chunk, resolver, fonts);
        if (clusters.empty()) {
            char_offset += codepoint_count(chunk.text);
            continue;
        }

        apply_writing_mode(text_node.writing_mode, clusters);
        apply_letter_spacing(chunk, clusters);
        apply_word_spacing(chunk, clusters);
        apply_length_adjust(chunk, clusters);

        auto curr_pos = resolve_clusters_positions(text_node, chunk, char_offset,
                                                   text_node.writing_mode, fonts.resolved, clusters);

        auto text_ts = tiny_skia_path::Transform::identity();
        if (text_node.writing_mode == WritingMode::TopToBottom) {
            if (chunk.text_flow.kind == TextFlow::Kind::Linear) {
                text_ts = text_ts.pre_rotate_at(90.0f, x, y);
            }
        }

        for (const auto& span : chunk.spans) {
            auto it = fonts.resolved.find(span.font);
            if (it == fonts.resolved.end() || !it->second) continue;
            const ResolvedFont& font = *it->second;

            const auto decoration_spans = collect_decoration_spans(span, clusters);

            auto span_ts = text_ts;
            span_ts = span_ts.pre_translate(x, y);
            if (chunk.text_flow.kind == TextFlow::Kind::Linear) {
                const float shift = resolve_baseline(span, font, text_node.writing_mode);
                // A horizontal flow shifts the transform, not the clusters,
                // because clusters may be rotated.
                span_ts = span_ts.pre_translate(0.0f, shift);
            }

            std::optional<usvg::Path> underline;
            std::optional<usvg::Path> overline;
            std::optional<usvg::Path> line_through;

            if (span.decoration.underline) {
                const float offset = text_node.writing_mode == WritingMode::LeftToRight
                                         ? -font.underline_position_at(span.font_size.get())
                                         : font.height(span.font_size.get()) / 2.0f;
                if (auto path = convert_decoration(offset, span, font, *span.decoration.underline,
                                                  decoration_spans, span_ts)) {
                    bbox = bbox.expand(path->data->bounds());
                    underline = std::move(path);
                }
            }

            if (span.decoration.overline) {
                const float offset = text_node.writing_mode == WritingMode::LeftToRight
                                         ? -font.ascent_at(span.font_size.get())
                                         : -font.height(span.font_size.get()) / 2.0f;
                if (auto path = convert_decoration(offset, span, font, *span.decoration.overline,
                                                  decoration_spans, span_ts)) {
                    bbox = bbox.expand(path->data->bounds());
                    overline = std::move(path);
                }
            }

            if (span.decoration.line_through) {
                const float offset = text_node.writing_mode == WritingMode::LeftToRight
                                         ? -font.line_through_position_at(span.font_size.get())
                                         : 0.0f;
                if (auto path = convert_decoration(offset, span, font, *span.decoration.line_through,
                                                  decoration_spans, span_ts)) {
                    bbox = bbox.expand(path->data->bounds());
                    line_through = std::move(path);
                }
            }

            auto fill = span.fill;
            if (fill) {
                // `fill-rule` is ignored for text; the subpath order must not matter.
                fill->rule = FillRule::NonZero;
            }

            auto converted = convert_span(span, clusters, span_ts);
            if (!converted) continue;
            bbox = bbox.expand(converted->second);

            std::vector<PositionedGlyph> positioned_glyphs;
            for (auto& gc : converted->first) {
                const auto cluster_ts = gc.cluster_transform();
                for (auto& pg : gc.glyphs) {
                    pg.cluster_ts = cluster_ts;
                    pg.span_ts = span_ts;
                    positioned_glyphs.push_back(pg);
                }
            }

            Span out_span;
            out_span.fill = fill;
            out_span.stroke = span.stroke;
            out_span.paint_order = span.paint_order;
            out_span.font_size = span.font_size;
            out_span.variations = span.font.variations;
            out_span.font_optical_sizing = span.font_optical_sizing;
            out_span.visible = span.visible;
            out_span.positioned_glyphs = std::move(positioned_glyphs);
            out_span.underline = std::move(underline);
            out_span.overline = std::move(overline);
            out_span.line_through = std::move(line_through);
            spans.push_back(std::move(out_span));
        }

        char_offset += codepoint_count(chunk.text);

        if (text_node.writing_mode == WritingMode::TopToBottom) {
            if (chunk.text_flow.kind == TextFlow::Kind::Linear) {
                std::swap(curr_pos.first, curr_pos.second);
            }
        }

        last_x = x + curr_pos.first;
        last_y = y + curr_pos.second;
    }

    const auto bbox_rect = bbox.to_non_zero_rect();
    if (!bbox_rect) return std::nullopt;
    return std::make_pair(std::move(spans), *bbox_rect);
}

// ---------------------------------------------------------------- text on path

std::vector<std::optional<PathNormal>> collect_normals(
    const Text& text, const std::vector<GlyphCluster>& clusters,
    const std::vector<std::pair<float, float>>& shifts, const tiny_skia_path::Path& path,
    float offset) {
    std::vector<double> offsets;
    std::vector<std::optional<PathNormal>> normals;
    offsets.reserve(clusters.size());
    normals.reserve(clusters.size());
    {
        float advance = offset;
        for (size_t i = 0; i < clusters.size(); ++i) {
            const float shift_x = shifts[i].first;
            // Clusters are rotated by the cluster's x-midpoint.
            const float half_width = clusters[i].width / 2.0f;
            const float cluster_offset = advance + shift_x + half_width;
            // Clusters outside the path have no normals.
            if (cluster_offset < 0.0f) normals.push_back(std::nullopt);
            offsets.push_back(double(cluster_offset));
            advance += clusters[i].advance;
        }
    }

    if (path.points().empty()) {
        // Rust indexes `path.points()[0]` unconditionally; an empty path yields
        // no normals at all.
        while (normals.size() < offsets.size()) normals.push_back(std::nullopt);
        return normals;
    }

    float prev_mx = path.points()[0].x;
    float prev_my = path.points()[0].y;
    float prev_x = prev_mx;
    float prev_y = prev_my;

    // Port of `create_curve_from_line`.
    auto create_curve_from_line = [](float px, float py, float x, float y) {
        const kurbo::Line line = kurbo::Line::new_(
            kurbo::Point::new_(double(px), double(py)), kurbo::Point::new_(double(x), double(y)));
        const kurbo::Point p1 = line.eval(0.33);
        const kurbo::Point p2 = line.eval(0.66);
        return kurbo::CubicBez::new_(line.p0, p1, p2, line.p1);
    };

    double length = 0.0;
    auto segments = path.segments();
    while (auto seg = segments.next()) {
        kurbo::CubicBez curve;
        switch (seg->kind) {
            case tiny_skia_path::PathSegment::Kind::MoveTo:
                prev_mx = seg->p1.x;
                prev_my = seg->p1.y;
                prev_x = seg->p1.x;
                prev_y = seg->p1.y;
                continue;
            case tiny_skia_path::PathSegment::Kind::LineTo:
                curve = create_curve_from_line(prev_x, prev_y, seg->p1.x, seg->p1.y);
                break;
            case tiny_skia_path::PathSegment::Kind::QuadTo: {
                const kurbo::QuadBez q = kurbo::QuadBez::new_(
                    kurbo::Point::new_(double(prev_x), double(prev_y)),
                    kurbo::Point::new_(double(seg->p1.x), double(seg->p1.y)),
                    kurbo::Point::new_(double(seg->p2.x), double(seg->p2.y)));
                curve = q.raise();
                break;
            }
            case tiny_skia_path::PathSegment::Kind::CubicTo:
                curve = kurbo::CubicBez::new_(
                    kurbo::Point::new_(double(prev_x), double(prev_y)),
                    kurbo::Point::new_(double(seg->p1.x), double(seg->p1.y)),
                    kurbo::Point::new_(double(seg->p2.x), double(seg->p2.y)),
                    kurbo::Point::new_(double(seg->p3.x), double(seg->p3.y)));
                break;
            case tiny_skia_path::PathSegment::Kind::Close:
                curve = create_curve_from_line(prev_x, prev_y, prev_mx, prev_my);
                break;
        }

        // The accuracy depends on the scale, so a tiny path scaled up still gets
        // the same precision.
        const double arclen_accuracy = [&] {
            constexpr double base = 0.5;
            const auto scale = text.abs_transform.get_scale();
            return base / std::sqrt(std::max(scale.first * scale.second, 1.0f));
        }();

        const double curve_len = curve.arclen(arclen_accuracy);

        while (normals.size() < offsets.size()) {
            const double cluster_offset = offsets[normals.size()];
            if (cluster_offset >= length && cluster_offset <= length + curve_len) {
                double t = curve.inv_arclen(cluster_offset - length, arclen_accuracy);
                t = std::clamp(t, 0.0, 1.0);
                const kurbo::Point pos = curve.eval(t);
                const kurbo::Vec2 d0 = curve.deriv().deriv_at(t);
                // Tangent: rotate the derivative by 90 degrees.
                const kurbo::Vec2 d{-d0.y, d0.x};
                const double angle = d.atan2() * (180.0 / 3.14159265358979323846) - 90.0;
                normals.push_back(PathNormal{float(pos.x), float(pos.y), float(angle)});
                if (normals.size() == offsets.size()) break;
            } else {
                break;
            }
        }

        length += curve_len;
        prev_x = float(curve.p3.x);
        prev_y = float(curve.p3.y);
    }

    // Clusters past the path end get no normal.
    while (normals.size() < offsets.size()) normals.push_back(std::nullopt);
    return normals;
}

float clusters_length(const std::vector<GlyphCluster>& clusters) {
    float w = 0.0f;
    for (const auto& c : clusters) w += c.advance;
    return w;
}

namespace {

/// Port of `resolve_relative_shifts`.
std::pair<std::vector<std::pair<float, float>>, std::vector<size_t>> resolve_relative_shifts(
    const Text& text, const TextChunk& chunk, size_t offset,
    const std::vector<GlyphCluster>& clusters) {
    // `dx`/`dy` shift a character and everything after it in logical order, while
    // clusters are in visual order, which differs for RTL.
    std::vector<size_t> logical_order(clusters.size());
    for (size_t i = 0; i < clusters.size(); ++i) logical_order[i] = i;
    std::stable_sort(logical_order.begin(), logical_order.end(), [&](size_t a, size_t b) {
        return clusters[a].byte_idx.value() < clusters[b].byte_idx.value();
    });

    std::vector<std::pair<float, float>> shifts(clusters.size(), {0.0f, 0.0f});
    float shift_x = 0.0f;
    float shift_y = 0.0f;
    for (size_t i : logical_order) {
        const size_t cp = offset + clusters[i].byte_idx.code_point_at(chunk.text);
        if (cp < text.dx.size()) shift_x += text.dx[cp];
        if (cp < text.dy.size()) shift_y += text.dy[cp];
        shifts[i] = {shift_x, shift_y};
    }
    return {shifts, logical_order};
}

} // namespace

std::pair<float, float> resolve_clusters_positions_path(
    const Text& text, const TextChunk& chunk, size_t char_offset, const TextPath& path,
    WritingMode writing_mode, const FontsCache& fonts_cache,
    std::vector<GlyphCluster>& clusters) {
    float last_x = 0.0f;
    float last_y = 0.0f;

    if (!path.path) return {last_x, last_y};

    auto [shifts, unused_order] =
        resolve_relative_shifts(text, chunk, char_offset, clusters);
    (void)unused_order;

    // In text-on-path mode the chunk's x/y offset the position along the path:
    // x in horizontal mode, y in vertical.
    const float chunk_offset = writing_mode == WritingMode::LeftToRight
                                   ? chunk.x.value_or(0.0f)
                                   : chunk.y.value_or(0.0f);

    const float start_offset =
        chunk_offset + path.start_offset + process_anchor(chunk.anchor, clusters_length(clusters));

    const auto normals = collect_normals(text, clusters, shifts, *path.path, start_offset);
    for (size_t i = 0; i < clusters.size(); ++i) {
        auto& cluster = clusters[i];
        const auto& normal = normals[i];
        const float dy = shifts[i].second;
        if (!normal) {
            // Hide clusters outside the text path.
            cluster.visible = false;
            continue;
        }

        // Decorations break at every cluster during text-on-path.
        cluster.has_relative_shift = true;

        const auto orig_ts = cluster.transform;

        // Clusters are rotated by the x-midpoint of their baseline position.
        const float half_width = cluster.width / 2.0f;
        cluster.transform = tiny_skia_path::Transform::identity();
        cluster.transform = cluster.transform.pre_translate(normal->x - half_width, normal->y);
        cluster.transform = cluster.transform.pre_rotate_at(normal->angle, half_width, 0.0f);

        const size_t cp = char_offset + cluster.byte_idx.code_point_at(chunk.text);

        float baseline_shift = 0.0f;
        if (const TextSpan* span = chunk_span_at(chunk, cluster.byte_idx)) {
            auto it = fonts_cache.find(span->font);
            if (it != fonts_cache.end() && it->second) {
                baseline_shift = -resolve_baseline(*span, *it->second, writing_mode);
            }
        }

        // Only `dy` is applied, since `dx` already went into the path offset.
        if (!approx_zero_ulps(dy, 4) || !approx_zero_ulps(baseline_shift, 4)) {
            const float shift = dy - baseline_shift;
            cluster.transform = cluster.transform.pre_translate(0.0f, shift);
        }

        if (cp < text.rotate.size()) {
            const float angle = text.rotate[cp];
            if (!approx_zero_ulps(angle, 4)) {
                cluster.transform = cluster.transform.pre_rotate(angle);
            }
        }

        // Any `lengthAdjust` transform is applied after text-on-path positioning.
        cluster.transform = cluster.transform.pre_concat(orig_ts);

        last_x = normal->x + cluster.advance;
        last_y = normal->y;
    }

    return {last_x, last_y};
}

std::pair<float, float> resolve_clusters_positions(const Text& text, const TextChunk& chunk,
                                                  size_t offset, WritingMode writing_mode,
                                                  const FontsCache& fonts_cache,
                                                  std::vector<GlyphCluster>& clusters) {
    if (clusters.empty()) return {0.0f, 0.0f};
    if (chunk.text_flow.kind == TextFlow::Kind::Path && chunk.text_flow.path) {
        return resolve_clusters_positions_path(text, chunk, offset, *chunk.text_flow.path,
                                               writing_mode, fonts_cache, clusters);
    }

    auto [shifts, logical_order] = resolve_relative_shifts(text, chunk, offset, clusters);
    const size_t first = logical_order[0];
    const size_t last = logical_order[logical_order.size() - 1];

    // Vertical text is laid out horizontally and rotated afterwards.
    if (writing_mode == WritingMode::TopToBottom) {
        for (auto& shift : shifts) shift = {shift.second, -shift.first};
    }

    for (size_t i = 1; i < clusters.size(); ++i) {
        if (shifts[i] != shifts[i - 1]) clusters[i].has_relative_shift = true;
    }

    float left = std::numeric_limits<float>::infinity();
    float right = -std::numeric_limits<float>::infinity();
    float advance = 0.0f;
    for (size_t i = 0; i < clusters.size(); ++i) {
        const float start = advance + shifts[i].first;
        const float end = start + clusters[i].advance - clusters[i].text_length_spacing;
        left = std::min(left, std::min(start, end));
        right = std::max(right, std::max(start, end));
        advance += clusters[i].advance;
    }

    float x = shifts[first].first - left + process_anchor(chunk.anchor, right - left);

    for (size_t i = 0; i < clusters.size(); ++i) {
        const size_t cp = offset + clusters[i].byte_idx.code_point_at(chunk.text);
        clusters[i].transform =
            clusters[i].transform.pre_translate(x + shifts[i].first, shifts[i].second);
        if (cp < text.rotate.size()) {
            const float angle = text.rotate[cp];
            if (!approx_zero_ulps(angle, 4)) {
                clusters[i].transform = clusters[i].transform.pre_rotate(angle);
                clusters[i].has_relative_shift = true;
            }
        }
        x += clusters[i].advance;
    }

    return {x + shifts[last].first, shifts[last].second};
}

// ---------------------------------------------------------------- decorations

std::vector<DecorationSpan> collect_decoration_spans(const TextSpan& span,
                                                     const std::vector<GlyphCluster>& clusters) {
    std::vector<DecorationSpan> spans;
    bool started = false;
    float width = 0.0f;
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();

    for (const auto& cluster : clusters) {
        if (span_contains(span, cluster.byte_idx)) {
            if (started && cluster.has_relative_shift) {
                started = false;
                spans.push_back(DecorationSpan{width, transform});
            }
            if (!started) {
                width = cluster.advance;
                started = true;
                transform = cluster.transform;
            } else {
                width += cluster.advance;
            }
        } else if (started) {
            spans.push_back(DecorationSpan{width, transform});
            started = false;
        }
    }
    if (started) spans.push_back(DecorationSpan{width, transform});
    return spans;
}

std::optional<usvg::Path> convert_decoration(
    float dy, const TextSpan& span, const ResolvedFont& font,
    const TextDecorationStyle& decoration, const std::vector<DecorationSpan>& decoration_spans,
    tiny_skia_path::Transform transform) {
    if (decoration_spans.empty()) return std::nullopt;

    const float thickness = font.underline_thickness_at(span.font_size.get());

    tiny_skia_path::PathBuilder builder;
    for (const auto& dec_span : decoration_spans) {
        const auto rect =
            tiny_skia_path::NonZeroRect::from_xywh(0.0f, -thickness / 2.0f, dec_span.width,
                                                   thickness);
        if (!rect) continue;
        const auto ts = dec_span.transform.pre_translate(0.0f, dy);
        const auto path = tiny_skia_path::PathBuilder::from_rect(rect->to_rect());
        const auto transformed_rect = path.transform(ts);
        if (!transformed_rect) continue;
        builder.push_path(*transformed_rect);
    }

    auto path_data = std::move(builder).finish();
    if (!path_data) return std::nullopt;
    auto transformed = path_data->transform(transform);
    if (!transformed) return std::nullopt;

    // Rust: `Path::new(Box::default(), span.visible, decoration.fill.take(),
    // decoration.stroke.take(), decoration.paint_order,
    // ShapeRendering::default(), Arc::new(path_data), Transform::default())`.
    usvg::Path path;
    path.visible = span.visible;
    path.fill = decoration.fill;
    path.stroke = decoration.stroke;
    path.paint_order = decoration.paint_order;
    path.rendering_mode = ShapeRendering::GeometricPrecision;
    path.data = std::make_shared<tiny_skia_path::Path>(std::move(*transformed));
    path.abs_transform = tiny_skia_path::Transform::identity();
    return path;
}

float resolve_baseline(const TextSpan& span, const ResolvedFont& font,
                       WritingMode writing_mode) {
    float shift = -resolve_baseline_shift_inner(span, font);
    // TODO: support vertical layout as well.
    if (writing_mode == WritingMode::LeftToRight) {
        if (span.alignment_baseline == AlignmentBaseline::Auto ||
            span.alignment_baseline == AlignmentBaseline::Baseline) {
            shift += font.dominant_baseline_shift(span.dominant_baseline, span.font_size.get());
        } else {
            shift += font.alignment_baseline_shift(span.alignment_baseline, span.font_size.get());
        }
    }
    return shift;
}

bool span_contains(const TextSpan& span, ByteIndex byte_offset) {
    return byte_offset.value() >= span.start && byte_offset.value() < span.end;
}

const TextSpan* chunk_span_at(const TextChunk& chunk, ByteIndex byte_offset) {
    for (const auto& span : chunk.spans) {
        if (span_contains(span, byte_offset)) return &span;
    }
    return nullptr;
}

bool is_word_separator_characters(uint32_t c) {
    return c == 0x0020 || c == 0x00A0 || c == 0x1361 || c == 0x010100 || c == 0x010101 ||
           c == 0x01039F || c == 0x01091F;
}

float process_anchor(TextAnchor anchor, float text_width) {
    switch (anchor) {
        case TextAnchor::Start: return 0.0f;
        case TextAnchor::Middle: return -text_width / 2.0f;
        case TextAnchor::End: return -text_width;
    }
    return 0.0f;
}

} // namespace usvg::text
