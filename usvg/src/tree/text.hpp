// Port of usvg/src/tree/text.rs

#pragma once

#include "mod.hpp"

#include <svgtypes/src/font.hpp>
#include <floating_point.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace usvg {

/// A font stretch property.
enum class FontStretch {
    UltraCondensed,
    ExtraCondensed,
    Condensed,
    SemiCondensed,
    Normal,
    SemiExpanded,
    Expanded,
    ExtraExpanded,
    UltraExpanded,
};

/// A font variation axis setting.
///
/// Used for variable fonts to specify axis values like weight, width, etc.
struct FontVariation {
    /// The 4-byte axis tag (e.g., `b"wght"` for weight).
    std::array<uint8_t, 4> tag{};
    /// The axis value.
    float value = 0.0f;

    /// Port of `FontVariation::new`.
    static FontVariation new_(std::array<uint8_t, 4> tag, float value) {
        return FontVariation{tag, value};
    }

    /// Port of the manual `PartialEq`: compares `value` by bits so that NaN and
    /// `-0.0` compare exactly like Rust.
    bool operator==(const FontVariation& o) const;
    bool operator!=(const FontVariation& o) const { return !(*this == o); }
};

/// A font style property.
enum class FontStyle {
    /// A face that is neither italic not obliqued.
    Normal,
    /// A form that is generally cursive in nature.
    Italic,
    /// A typically-sloped version of the regular face.
    Oblique,
};

/// Text font properties.
struct Font {
    /// A list of family names. Never empty.
    std::vector<svgtypes::FontFamily> families;
    FontStyle style = FontStyle::Normal;
    FontStretch stretch = FontStretch::Normal;
    uint16_t weight = 400;
    std::vector<FontVariation> variations;

    // Port of the `Font` accessors (`families`, `style`, `stretch`, `weight`,
    // `variations`).
    const std::vector<svgtypes::FontFamily>& families_get() const { return families; }
    FontStyle style_get() const { return style; }
    FontStretch stretch_get() const { return stretch; }
    uint16_t weight_get() const { return weight; }
    const std::vector<FontVariation>& variations_get() const { return variations; }

    /// Port of the derived `Ord` on `Font`: field order, `families` first.
    bool operator<(const Font& o) const {
        if (families != o.families) return families < o.families;
        if (style != o.style) return style < o.style;
        if (stretch != o.stretch) return stretch < o.stretch;
        if (weight != o.weight) return weight < o.weight;
        if (variations.size() != o.variations.size()) return variations.size() < o.variations.size();
        for (size_t i = 0; i < variations.size(); ++i) {
            const auto& a = variations[i];
            const auto& b = o.variations[i];
            if (a.tag != b.tag) return a.tag < b.tag;
            if (a.value != b.value) return a.value < b.value;
        }
        return false;
    }
};

/// A dominant baseline property.
enum class DominantBaseline {
    Auto,
    UseScript,
    NoChange,
    ResetSize,
    Ideographic,
    Alphabetic,
    Hanging,
    Mathematical,
    Central,
    Middle,
    TextAfterEdge,
    TextBeforeEdge,
};

/// An alignment baseline property.
enum class AlignmentBaseline {
    Auto,
    Baseline,
    BeforeEdge,
    TextBeforeEdge,
    Middle,
    Central,
    AfterEdge,
    TextAfterEdge,
    Ideographic,
    Alphabetic,
    Hanging,
    Mathematical,
};

/// A baseline shift property.
///
/// C++ deviation: Rust's `BaselineShift::Number(f32)` is modelled as a tag plus
/// a payload field, matching the port's enum-with-payload convention.
struct BaselineShift {
    enum class Kind { Baseline, Subscript, Superscript, Number };
    Kind kind = Kind::Baseline;
    float number = 0.0f;

    static BaselineShift baseline() { return {Kind::Baseline, 0.0f}; }
    static BaselineShift subscript() { return {Kind::Subscript, 0.0f}; }
    static BaselineShift superscript() { return {Kind::Superscript, 0.0f}; }
    // Deviation: Rust writes `BaselineShift::Number(v)`; `number` is already
    // taken by the payload field and `Kind::Number`, so the factory adds `_`.
    static BaselineShift number_(float v) { return {Kind::Number, v}; }

    bool operator==(const BaselineShift& o) const {
        return kind == o.kind && number == o.number;
    }
};

/// A length adjust property.
enum class LengthAdjust {
    Spacing,
    SpacingAndGlyphs,
};

/// A font optical sizing property.
enum class FontOpticalSizing {
    /// Automatically set `opsz` to match font size (browser default).
    Auto,
    /// Do not automatically adjust `opsz`.
    None,
};

/// A text span decoration style.
struct TextDecorationStyle {
    std::optional<Fill> fill;
    std::optional<Stroke> stroke;
    PaintOrder paint_order = PaintOrder::FillAndStroke;

    const std::optional<Fill>& fill_get() const { return fill; }
    const std::optional<Stroke>& stroke_get() const { return stroke; }
    PaintOrder paint_order_get() const { return paint_order; }
};

/// A text span decoration.
struct TextDecoration {
    std::optional<TextDecorationStyle> underline;
    std::optional<TextDecorationStyle> overline;
    std::optional<TextDecorationStyle> line_through;

    const std::optional<TextDecorationStyle>& underline_get() const { return underline; }
    const std::optional<TextDecorationStyle>& overline_get() const { return overline; }
    const std::optional<TextDecorationStyle>& line_through_get() const { return line_through; }
};

/// A text style span. Spans do not overlap inside a text chunk.
struct TextSpan {
    size_t start = 0;
    size_t end = 0;
    std::optional<Fill> fill;
    std::optional<Stroke> stroke;
    PaintOrder paint_order = PaintOrder::FillAndStroke;
    Font font;
    tiny_skia_path::NonZeroPositiveF32 font_size = *tiny_skia_path::NonZeroPositiveF32::new_(12.0f);
    bool small_caps = false;
    bool apply_kerning = false;
    FontOpticalSizing font_optical_sizing = FontOpticalSizing::Auto;
    TextDecoration decoration;
    DominantBaseline dominant_baseline = DominantBaseline::Auto;
    AlignmentBaseline alignment_baseline = AlignmentBaseline::Auto;
    /// Ordered from `text` element down to the actual `span` element.
    std::vector<BaselineShift> baseline_shift;
    bool visible = true;
    float letter_spacing = 0.0f;
    float word_spacing = 0.0f;
    std::optional<float> text_length;
    LengthAdjust length_adjust = LengthAdjust::Spacing;

    size_t start_get() const { return start; }
    size_t end_get() const { return end; }
    const std::optional<Fill>& fill_get() const { return fill; }
    const std::optional<Stroke>& stroke_get() const { return stroke; }
    PaintOrder paint_order_get() const { return paint_order; }
    const Font& font_get() const { return font; }
    tiny_skia_path::NonZeroPositiveF32 font_size_get() const { return font_size; }
    bool small_caps_get() const { return small_caps; }
    bool apply_kerning_get() const { return apply_kerning; }
    FontOpticalSizing font_optical_sizing_get() const { return font_optical_sizing; }
    const TextDecoration& decoration_get() const { return decoration; }
    DominantBaseline dominant_baseline_get() const { return dominant_baseline; }
    AlignmentBaseline alignment_baseline_get() const { return alignment_baseline; }
    const std::vector<BaselineShift>& baseline_shift_get() const { return baseline_shift; }
    bool is_visible() const { return visible; }
    float letter_spacing_get() const { return letter_spacing; }
    float word_spacing_get() const { return word_spacing; }
    std::optional<float> text_length_get() const { return text_length; }
    LengthAdjust length_adjust_get() const { return length_adjust; }
};

/// A text chunk anchor property.
enum class TextAnchor {
    Start,
    Middle,
    End,
};

/// A path used by text-on-path.
struct TextPath {
    NonEmptyString id{""};
    /// A text offset in SVG coordinates. Percentage values already resolved.
    float start_offset = 0.0f;
    std::shared_ptr<tiny_skia_path::Path> path;

    const std::string& id_get() const { return id.get(); }
    float start_offset_get() const { return start_offset; }
    const tiny_skia_path::Path* path_get() const { return path.get(); }
};

/// A text chunk flow property.
struct TextFlow {
    enum class Kind { Linear, Path };
    Kind kind = Kind::Linear;
    std::shared_ptr<TextPath> path;

    static TextFlow linear() { return {Kind::Linear, nullptr}; }
    static TextFlow path_flow(std::shared_ptr<TextPath> p) { return {Kind::Path, std::move(p)}; }
};

/// A text chunk. Text alignment and BIDI reordering can only be done inside a
/// text chunk.
struct TextChunk {
    std::optional<float> x;
    std::optional<float> y;
    TextAnchor anchor = TextAnchor::Start;
    std::vector<TextSpan> spans;
    TextFlow text_flow;
    std::string text;

    std::optional<float> x_get() const { return x; }
    std::optional<float> y_get() const { return y; }
    TextAnchor anchor_get() const { return anchor; }
    const std::vector<TextSpan>& spans_get() const { return spans; }
    /// C++ deviation: Rust clones the `Arc` here; the port returns a const ref.
    const TextFlow& text_flow_get() const { return text_flow; }
    const std::string& text_get() const { return text; }
};

/// A writing mode.
///
/// Note: the pinned `usvg` body only distinguishes these two variants; the
/// former `HorizontalTb/VerticalRl/VerticalLr` scaffold was wrong.
enum class WritingMode {
    LeftToRight,
    TopToBottom,
};

struct Group;

namespace text {
/// Defined in `text/layout.hpp` (port of `usvg/src/text/layout.rs`'s `Span`).
/// Forward-declared here because `Text` stores them and `Span` stores `Fill`
/// and friends, which `tree/text.hpp` cannot include without a cycle.
struct Span;
} // namespace text

/// A text element. `text` element in SVG.
struct Text {
    std::string id;
    TextRendering rendering_mode = TextRendering::OptimizeLegibility;
    /// One offset for each Unicode codepoint.
    std::vector<float> dx;
    /// One offset for each Unicode codepoint.
    std::vector<float> dy;
    /// One angle for each Unicode codepoint.
    std::vector<float> rotate;
    WritingMode writing_mode = WritingMode::LeftToRight;
    std::vector<TextChunk> chunks;
    tiny_skia_path::Transform abs_transform = tiny_skia_path::Transform::identity();
    tiny_skia_path::Rect bounding_box{};
    tiny_skia_path::Rect abs_bounding_box{};
    tiny_skia_path::Rect stroke_bounding_box{};
    tiny_skia_path::Rect abs_stroke_bounding_box{};
    std::shared_ptr<Group> flattened;
    /// Port of `Text::layouted` (`crate::layout::Span`).
    ///
    /// `layout::Span` is defined in `text/layout.hpp`, which includes this file,
    /// so the vector is held by a `shared_ptr` to keep the type complete here and
    /// still give callers the same element type.
    std::shared_ptr<std::vector<text::Span>> layouted;

    const std::string& id_get() const { return id; }
    TextRendering rendering_mode_get() const { return rendering_mode; }
    const std::vector<float>& dx_get() const { return dx; }
    const std::vector<float>& dy_get() const { return dy; }
    const std::vector<float>& rotate_get() const { return rotate; }
    WritingMode writing_mode_get() const { return writing_mode; }
    const std::vector<TextChunk>& chunks_get() const { return chunks; }
    tiny_skia_path::Transform abs_transform_get() const { return abs_transform; }
    tiny_skia_path::Rect bounding_box_get() const { return bounding_box; }
    tiny_skia_path::Rect abs_bounding_box_get() const { return abs_bounding_box; }
    tiny_skia_path::Rect stroke_bounding_box_get() const { return stroke_bounding_box; }
    tiny_skia_path::Rect abs_stroke_bounding_box_get() const { return abs_stroke_bounding_box; }
    const Group* flattened_get() const { return flattened.get(); }
    const std::vector<text::Span>& layouted_get() const { return *layouted; }

    // Port of `Text::subroots`.
    void subroots(std::vector<const Group*>& out) const;
};

/// Port of the `Default` impls (Rust derives `Default` via explicit impls).
inline FontStretch font_stretch_default() { return FontStretch::Normal; }
inline FontStyle font_style_default() { return FontStyle::Normal; }
inline DominantBaseline dominant_baseline_default() { return DominantBaseline::Auto; }
inline AlignmentBaseline alignment_baseline_default() { return AlignmentBaseline::Auto; }
inline LengthAdjust length_adjust_default() { return LengthAdjust::Spacing; }
inline FontOpticalSizing font_optical_sizing_default() { return FontOpticalSizing::Auto; }
inline TextAnchor text_anchor_default() { return TextAnchor::Start; }

} // namespace usvg
