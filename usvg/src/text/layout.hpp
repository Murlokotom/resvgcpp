// Port of usvg/src/text/layout.rs (types and the metric/baseline surface).
//
// This is the first slice of the largest remaining `usvg` file. It covers what
// the rest of the port needs before layout itself: `PositionedGlyph`, `Span`,
// `GlyphCluster`, `Glyph`, `ByteIndex`, `ResolvedFont` with its metric and
// baseline helpers, `FontsCache`, and the `resolve_font` derivation from
// `read-fonts` metrics. The chunk/shaping/layout functions (`layout_text`,
// `process_chunk`, `shape_text`, `convert_span`, the decoration builders and the
// text-on-path code) are the next slice.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "font.hpp"
#include "fontdb/src/lib.hpp"
#include "text/cache.hpp"
#include "tiny-skia-path/src/path.hpp"
#include "tiny-skia-path/src/transform.hpp"
#include "tree/geom.hpp"
#include "tree/text.hpp"
#include "unicode-script/src/lib.hpp"

namespace usvg::text {

class FontCache;
struct FontResolver;

/// Port of `ByteIndex`: a byte offset, guaranteed to be on a char boundary and
/// inside the text.
struct ByteIndex {
    size_t value_ = 0;

    static ByteIndex new_(size_t i) { return ByteIndex{i}; }
    /// Port of `ByteIndex::value`.
    size_t value() const { return value_; }
    /// Port of `ByteIndex::code_point_at`: the codepoint index of this byte
    /// offset within `text`.
    size_t code_point_at(std::string_view text) const;
    bool operator==(const ByteIndex& o) const = default;
};

/// Port of `ResolvedFont`.
struct ResolvedFont {
    fontdb::ID id;

    /// Design units per em (never zero; `resolve_font` rejects 0).
    uint16_t units_per_em = 0;

    // All values below are in font units.
    int16_t ascent = 0;
    int16_t descent = 0;
    uint16_t x_height = 0;

    int16_t underline_position = 0;
    uint16_t underline_thickness = 0;

    // The line-through thickness is the underline thickness, per the TrueType
    // spec.
    int16_t line_through_position = 0;

    int16_t subscript_offset = 0;
    int16_t superscript_offset = 0;

    /// Port of `ResolvedFont::scale`.
    float scale(float font_size) const { return font_size / float(units_per_em); }
    /// Port of `ResolvedFont::ascent`.
    float ascent_at(float font_size) const { return float(ascent) * scale(font_size); }
    /// Port of `ResolvedFont::descent`.
    float descent_at(float font_size) const { return float(descent) * scale(font_size); }
    /// Port of `ResolvedFont::height`.
    float height(float font_size) const { return ascent_at(font_size) - descent_at(font_size); }
    /// Port of `ResolvedFont::x_height`.
    float x_height_at(float font_size) const { return float(x_height) * scale(font_size); }
    /// Port of `ResolvedFont::underline_position`.
    float underline_position_at(float font_size) const {
        return float(underline_position) * scale(font_size);
    }
    /// Port of `ResolvedFont::underline_thickness`.
    float underline_thickness_at(float font_size) const {
        return float(underline_thickness) * scale(font_size);
    }
    /// Port of `ResolvedFont::line_through_position`.
    float line_through_position_at(float font_size) const {
        return float(line_through_position) * scale(font_size);
    }
    /// Port of `ResolvedFont::subscript_offset`.
    float subscript_offset_at(float font_size) const {
        return float(subscript_offset) * scale(font_size);
    }
    /// Port of `ResolvedFont::superscript_offset`.
    float superscript_offset_at(float font_size) const {
        return float(superscript_offset) * scale(font_size);
    }

    /// Port of `ResolvedFont::dominant_baseline_shift`.
    float dominant_baseline_shift(DominantBaseline baseline, float font_size) const;
    /// Port of `ResolvedFont::alignment_baseline_shift`. Hardcoded values, as
    /// Chrome uses (see the Rust comment block for why).
    float alignment_baseline_shift(AlignmentBaseline alignment, float font_size) const;
};

/// Port of `Glyph`: one shaped glyph, still in font units.
struct Glyph {
    ByteIndex byte_idx;
    /// The length in bytes of the cluster this glyph belongs to.
    size_t cluster_len = 0;
    /// The text that produced this glyph.
    std::string text;
    /// Port of `GlyphId` (from `text/cache.hpp`).
    GlyphId id;
    /// Offsets and advance in font units (HarfBuzz at `upem`).
    int32_t dx = 0;
    int32_t dy = 0;
    int32_t width = 0;
    /// The font this glyph came from.
    std::shared_ptr<ResolvedFont> font;

    /// Port of `Glyph::is_missing`.
    /// Port of `Glyph::is_missing`: glyph 0 is the notdef glyph.
    bool is_missing() const { return id.value == 0; }
};

/// Port of `FontsCache` (`HashMap<Font, Arc<ResolvedFont>>`).
using FontsCache = std::map<Font, std::shared_ptr<ResolvedFont>>;

/// Port of `resolve_font`: derives `ResolvedFont` from the loaded face's
/// `read-fonts` metrics, rejecting an out-of-range `unitsPerEm` as `ttf-parser`
/// used to.
std::optional<ResolvedFont> resolve_font(fontdb::ID id,
                                        const std::vector<FontVariation>& variations,
                                        FontCache& fonts);

/// Port of `span_contains`.
bool span_contains(const TextSpan& span, ByteIndex byte_offset);
/// Port of `chunk_span_at`.
const TextSpan* chunk_span_at(const TextChunk& chunk, ByteIndex byte_offset);
/// Port of `is_word_separator_characters`.
bool is_word_separator_characters(uint32_t c);

/// Port of `PositionedGlyph`: a glyph already positioned within its span.
struct PositionedGlyph {
    /// The glyph's own transform inside the cluster (zalgo offsets).
    tiny_skia_path::Transform glyph_ts = tiny_skia_path::Transform::identity();
    /// The cluster's transform.
    tiny_skia_path::Transform cluster_ts = tiny_skia_path::Transform::identity();
    /// The span's transform.
    tiny_skia_path::Transform span_ts = tiny_skia_path::Transform::identity();
    /// The font's design units per em.
    uint16_t units_per_em = 0;
    /// The font size the glyph is scaled to.
    float font_size = 0.0f;
    /// The glyph id.
    GlyphId id;
    /// The original text this glyph came from.
    std::string text;
    /// The font the glyph came from.
    fontdb::ID font;

    /// Port of `PositionedGlyph::transform`.
    tiny_skia_path::Transform transform() const;
    /// Port of `PositionedGlyph::outline_transform`.
    tiny_skia_path::Transform outline_transform() const;
};

/// Port of `GlyphCluster`.
struct GlyphCluster {
    ByteIndex byte_idx;
    /// The codepoint the cluster starts with.
    uint32_t codepoint = 0;
    float width = 0.0f;
    float advance = 0.0f;
    float text_length_spacing = 0.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    bool has_relative_shift = false;
    std::vector<PositionedGlyph> glyphs;
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    tiny_skia_path::Transform path_transform = tiny_skia_path::Transform::identity();
    bool visible = true;

    /// Port of `GlyphCluster::height`.
    float height() const { return ascent - descent; }
    /// Port of `GlyphCluster::transform`: `path_transform.post_concat(transform)`.
    /// The order matters — `post_concat` is not commutative, and vertical
    /// (`writing-mode: tb`) layout puts the -90° rotation in `path_transform`.
    tiny_skia_path::Transform cluster_transform() const {
        return path_transform.post_concat(transform);
    }
};

/// Port of `GlyphClusters`: groups glyphs that share a byte index.
struct GlyphClusters {
    const std::vector<Glyph>* data = nullptr;
    size_t idx = 0;

    explicit GlyphClusters(const std::vector<Glyph>& data) : data(&data) {}
    /// Port of `GlyphClusters::next`: yields the index range of the next cluster
    /// and its byte index, or `nullopt` at the end.
    std::optional<std::pair<std::pair<size_t, size_t>, ByteIndex>> next();
};

/// Port of `script_supports_letter_spacing`.
bool script_supports_letter_spacing(unicode_script::Script script);

/// Port of `process_chunk`.
std::vector<GlyphCluster> process_chunk(const TextChunk& chunk, const FontResolver& resolver,
                                        FontCache& fonts);

/// Port of `form_glyph_clusters`.
GlyphCluster form_glyph_clusters(const std::vector<Glyph>& glyphs, std::string_view text,
                                 float font_size);

/// Port of `apply_writing_mode`.
void apply_writing_mode(WritingMode writing_mode, std::vector<GlyphCluster>& clusters);
/// Port of `apply_letter_spacing`.
void apply_letter_spacing(const TextChunk& chunk, std::vector<GlyphCluster>& clusters);
/// Port of `apply_word_spacing`.
void apply_word_spacing(const TextChunk& chunk, std::vector<GlyphCluster>& clusters);
/// Port of `apply_length_adjust`.
void apply_length_adjust(const TextChunk& chunk, std::vector<GlyphCluster>& clusters);

/// Port of `convert_span`: the visible clusters of `span`, plus their bbox.
std::optional<std::pair<std::vector<GlyphCluster>, BBox>> convert_span(
    const TextSpan& span, const std::vector<GlyphCluster>& clusters,
    tiny_skia_path::Transform text_ts);

/// Port of `usvg/src/text/layout.rs`'s `Span`: the laid-out, painted span.
struct Span {
    std::optional<Fill> fill;
    std::optional<Stroke> stroke;
    PaintOrder paint_order = PaintOrder::FillAndStroke;
    tiny_skia_path::NonZeroPositiveF32 font_size =
        *tiny_skia_path::NonZeroPositiveF32::new_(12.0f);
    std::vector<FontVariation> variations;
    FontOpticalSizing font_optical_sizing = FontOpticalSizing::Auto;
    bool visible = true;
    std::vector<PositionedGlyph> positioned_glyphs;
    /// Rust stores a boxed `Path` node here (it carries the decoration's own
    /// fill/stroke/paint-order and `visible`), not just the geometry.
    std::optional<usvg::Path> underline;
    std::optional<usvg::Path> overline;
    std::optional<usvg::Path> line_through;
};

/// Port of `DecorationSpan`.
struct DecorationSpan {
    float width = 0.0f;
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
};

/// Port of `collect_decoration_spans`.
std::vector<DecorationSpan> collect_decoration_spans(const TextSpan& span,
                                                     const std::vector<GlyphCluster>& clusters);

/// Port of `convert_decoration`: returns a complete `Path` node carrying the
/// decoration's own fill/stroke/paint-order (the `TextDecorationStyle`), which is
/// what lets a `text-decoration` declared on an ancestor paint differently from
/// the glyphs of the span that inherits it.
std::optional<usvg::Path> convert_decoration(
    float dy, const TextSpan& span, const ResolvedFont& font, const TextDecorationStyle& decoration,
    const std::vector<DecorationSpan>& decoration_spans,
    tiny_skia_path::Transform transform);

/// Port of `resolve_baseline`.
float resolve_baseline(const TextSpan& span, const ResolvedFont& font, WritingMode writing_mode);

/// Port of `resolve_clusters_positions`: sets each cluster's transform and returns
/// the last text position. `path` is the text-on-path geometry, or `nullptr` for
/// a linear flow.
std::pair<float, float> resolve_clusters_positions(
    const Text& text, const TextChunk& chunk, size_t char_offset, WritingMode writing_mode,
    const FontsCache& fonts_cache, std::vector<GlyphCluster>& clusters);

/// Port of `PathNormal`.
struct PathNormal {
    float x = 0.0f;
    float y = 0.0f;
    float angle = 0.0f;
};

/// Port of `collect_normals`: the position and tangent angle of every cluster
/// along the path, `nullopt` for clusters past the path's end.
std::vector<std::optional<PathNormal>> collect_normals(
    const Text& text, const std::vector<GlyphCluster>& clusters,
    const std::vector<std::pair<float, float>>& shifts, const tiny_skia_path::Path& path,
    float offset);

/// Port of `layout_text`: the full text layout. Returns the laid-out spans and
/// their bounding box.
std::optional<std::pair<std::vector<Span>, tiny_skia_path::NonZeroRect>> layout_text(
    const Text& text_node, const FontResolver& resolver, FontCache& fonts);

/// Port of `resolve_clusters_positions_path`.
std::pair<float, float> resolve_clusters_positions_path(
    const Text& text, const TextChunk& chunk, size_t char_offset,
    const TextPath& path, WritingMode writing_mode, const FontsCache& fonts_cache,
    std::vector<GlyphCluster>& clusters);

/// Port of `clusters_length`.
float clusters_length(const std::vector<GlyphCluster>& clusters);

/// Port of `shape_text_with_font`: BIDI reordering plus shaping with one font.
/// Returns `nullopt` where Rust's `?` would bail out.
std::optional<std::vector<Glyph>> shape_text_with_font(
    std::string_view text, std::shared_ptr<ResolvedFont> font, bool small_caps, bool apply_kerning,
    const std::vector<FontVariation>& variations, FontCache& fonts);

/// Port of `shape_text`: shaping with font fallback.
std::vector<Glyph> shape_text(std::string_view text, std::shared_ptr<ResolvedFont> font,
                              bool small_caps, bool apply_kerning,
                              const std::vector<FontVariation>& variations, float font_size,
                              FontOpticalSizing font_optical_sizing,
                              const struct FontResolver& resolver, FontCache& fonts);

/// Port of `process_anchor`.
float process_anchor(TextAnchor anchor, float text_width);

} // namespace usvg::text
