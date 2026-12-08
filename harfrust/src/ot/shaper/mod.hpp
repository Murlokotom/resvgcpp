// Port of harfrust-0.16.1/src/ot/shaper/mod.rs: the shaper trait and the
// per-script selection.
//
// A "shaper" is a table of optional hooks. `shape()` calls `categorize` to pick
// one from the script and the font's GSUB script tag, then it drives the hooks
// at fixed points: collect features while building a plan, preprocess text,
// decompose/compose during normalisation, set masks, reorder marks, and
// postprocess glyphs.
//
// The port keeps the same table and the same `categorize` order. A hook that is
// not ported yet is `nullptr`, which `shape()` treats exactly as upstream treats
// an absent hook — so a script whose shaper is missing still shapes, just with
// the default behaviour.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "buffer.hpp"
#include "direction.hpp"
#include "script.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust::ot {

/// Port of `NormalizationMode`.
enum class NormalizationMode : uint8_t {
    None,
    Decomposed,
    /// Never composes base to base.
    ComposedDiacritics,
    /// Fully decomposes and recomposes.
    ComposedDiacriticsNoShortCircuit,
    Auto,
};

/// Port of `ZeroWidthMarks`.
enum class ZeroWidthMarks : uint8_t {
    None,
    ByGdefEarly,
    ByGdefLate,
};

/// Port of `MAX_COMBINING_MARKS`.
inline constexpr size_t MAX_COMBINING_MARKS = 32;

/// Port of the `OT_SHAPER_VAR_U8_*` buffer variables (category, auxiliary).
/// Rust packs them into the second `u32` word; the port spells them out on
/// `GlyphInfo`, like its other buffer variables.
/// (Declared in `buffer_glyph.hpp`.)

/// Port of the shaper's two function-pointer types.
///
/// C++ deviation: Rust threads a `NormalizeContext` through them, which would
/// need `ShapePlan` and `ShaperFont` — types the port has not built yet. The
/// hooks the port actually implements take the buffer; the plan-dependent ones
/// arrive with `shape()`.
/// Port of `collect_features` / `override_features`: the hooks that add
/// features to a plan's map.
///
/// The planner lives in `harfrust::ShapePlanner`, and this header cannot include
/// it (it includes this one). The hook therefore takes the planner as a void
/// pointer, which the planner casts back; the alternative — threading a new
/// interface — would not match Rust, where the hook is `fn(&mut ShapePlanner)`.
using CollectFeaturesFn = void (*)(void* planner);

using PreprocessTextFn = std::optional<bool> (*)(Buffer& buffer);
using PostprocessGlyphsFn = void (*)(Buffer& buffer);
using SetupMasksFn = void (*)(Buffer& buffer);
using ReorderMarksFn = void (*)(Buffer& buffer, size_t start, size_t end);

/// Port of `OtShaper`.
///
/// Only the hooks the port has ported are representable; the rest are omitted
/// rather than stubbed, so `shape()` cannot silently call a hook that does
/// nothing. Each field notes the Rust name it mirrors.
struct OtShaper {
    /// Port of `collect_features`.
    CollectFeaturesFn collect_features = nullptr;
    /// Port of `override_features`.
    CollectFeaturesFn override_features = nullptr;
    /// Rust `create_data`: None; the port has no plan data yet.
    /// Port of `preprocess_text`.
    PreprocessTextFn preprocess_text = nullptr;
    /// Port of `postprocess_glyphs`.
    PostprocessGlyphsFn postprocess_glyphs = nullptr;
    /// Port of `normalization_preference`.
    NormalizationMode normalization_preference = NormalizationMode::Auto;
    /// Rust `decompose`/`compose`: None until normalisation is ported.
    /// Port of `setup_masks`.
    SetupMasksFn setup_masks = nullptr;
    /// Port of `gpos_tag`: a GPOS is applied only if it has this script tag.
    std::optional<Tag> gpos_tag;
    /// Port of `reorder_marks`.
    ReorderMarksFn reorder_marks = nullptr;
    /// Port of `zero_width_marks`.
    ZeroWidthMarks zero_width_marks = ZeroWidthMarks::ByGdefLate;
    /// Port of `fallback_position`.
    bool fallback_position = true;
};

/// The shapers the port has ported. Each is declared here and defined in the
/// file named after its Rust source.
extern const OtShaper DEFAULT_SHAPER;
extern const OtShaper HEBREW_SHAPER;
extern const OtShaper HANGUL_SHAPER;
extern const OtShaper THAI_SHAPER;
extern const OtShaper ARABIC_SHAPER;
/// Port of `INDIC_SHAPER`: the fields a plan reads are real (no mark
/// zeroing, no fallback positioning); its hooks are absent until the
/// shaper is ported, so `shape()` cannot call a no-op.
extern const OtShaper INDIC_SHAPER;
extern const OtShaper ARABIC_SHAPER;
/// Port of `INDIC_SHAPER`: the fields a plan reads are real (no mark
/// zeroing, no fallback positioning); its hooks are absent until the
/// shaper is ported, so `shape()` cannot call a no-op.
extern const OtShaper INDIC_SHAPER;

/// Port of `hangul.rs`'s `collect_features_hangul`.
void collect_features_hangul(void* planner);

/// Port of `hangul.rs`'s `override_features_hangul`.
void override_features_hangul(void* planner);

/// Port of `arabic.rs`'s `collect_features` for the Arabic script itself.
void collect_features_arabic(void* planner);

/// Port of `hebrew.rs`'s `compose`: Hebrew presentation-form shaping on top of
/// Unicode composition.
///
/// Rust passes a `NormalizeContext`; the only field it reads is
/// `plan.has_gpos_mark`, so the port takes that as a parameter instead.
[[nodiscard]] std::optional<uint32_t> hebrew_compose(uint32_t a, uint32_t b,
                                                     bool has_gpos_mark);

/// Port of `hangul.rs`'s `preprocess_text_hangul`: chooses between a
/// syllable's precomposed, partially precomposed and fully decomposed forms,
/// and gives the resulting jamo their `ljmo`/`vjmo`/`tjmo` feature.
///
/// Rust's hook takes the plan and the font; this one only needs the font.
[[nodiscard]] std::optional<bool> preprocess_text_hangul(Buffer& buffer,
                                                         const ShaperFont& font);

/// Port of `thai.rs`'s `preprocess_text`: decomposes SARA AM into NIKHAHIT +
/// SARA AA and moves the NIKHAHIT back over the above-base marks, then runs the
/// private-use fallback when the font has no Thai GSUB.
///
/// `apply_pua_shaping` is Rust's `plan.script == THAI && !plan.ot_map.found_script(Gsub)`,
/// passed in because the plan is not ported yet.
[[nodiscard]] std::optional<bool> thai_preprocess_text(Buffer& buffer,
                                                       const ShaperFont& font,
                                                       bool apply_pua_shaping);

/// Port of `arabic.rs`'s `arabic_joining`: assigns each glyph its shaping action
/// from its joining type and its neighbours'.
[[nodiscard]] bool arabic_joining(Buffer& buffer);

/// Port of `mongolian_variation_selectors`.
void mongolian_variation_selectors(Buffer& buffer);

/// Port of `reorder_marks_arabic`.
void reorder_marks_arabic(Buffer& buffer, size_t start, size_t end);

/// Port of `categorize`: picks the shaper for a script.
///
/// `gsub_script` is the script tag the font's GSUB actually selected, which
/// several branches test: a font designed for `DFLT`/`latn` gets the default
/// shaper even in a script that has a dedicated one.
[[nodiscard]] const OtShaper& categorize(Script script, Direction direction,
                                         std::optional<Tag> gsub_script);

} // namespace harfrust::ot
