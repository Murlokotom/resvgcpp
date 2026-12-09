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

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "buffer.hpp"
#include "ot/shaper/arabic_fallback.hpp"
#include "direction.hpp"
#include "script.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust {
struct ShapePlan;
}

namespace harfrust::normalize {
struct NormalizeContext;
}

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

/// Port of the shaper's function-pointer types.
///
/// Port of `collect_features` / `override_features`: the hooks that add
/// features to a plan's map.
///
/// The planner lives in `harfrust::ShapePlanner`, and this header cannot include
/// it (it includes this one). The hook therefore takes the planner as a void
/// pointer, which the planner casts back; the alternative — threading a new
/// interface — would not match Rust, where the hook is `fn(&mut ShapePlanner)`.
using CollectFeaturesFn = void (*)(void* planner);

/// Port of `create_data`: called at the end of plan building, and whatever it
/// returns is what `plan.data()` sees later.
using CreateDataFn = std::shared_ptr<void> (*)(const ShapePlan& plan);

/// Port of `DecomposeFn` / `ComposeFn`. Rust passes the `NormalizeContext`,
/// which carries the plan and the buffer; the port does the same, so the types
/// live here while `NormalizeContext` itself lives in `normalize.hpp` (which
/// includes this header).
using DecomposeFn = std::optional<std::pair<uint32_t, uint32_t>> (*)(const normalize::NormalizeContext&,
                                                                   uint32_t ab);
using ComposeFn = std::optional<uint32_t> (*)(const normalize::NormalizeContext&, uint32_t a,
                                              uint32_t b);

/// Port of `preprocess_text`: `fn(&ShapePlan, &ShaperFont, &mut Buffer) -> Option<()>`.
/// `false` is Rust's `None`, which fails the buffer.
using PreprocessTextFn = bool (*)(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer);
/// Port of `postprocess_glyphs`: `fn(&ShapePlan, &ShaperFont, &mut Buffer)`.
using PostprocessGlyphsFn = void (*)(const ShapePlan& plan, const ShaperFont& font,
                                    Buffer& buffer);
using SetupMasksFn = void (*)(const ShapePlan& plan, Buffer& buffer);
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
    /// Port of `create_data`.
    CreateDataFn create_data = nullptr;
    /// Port of `preprocess_text`.
    PreprocessTextFn preprocess_text = nullptr;
    /// Port of `postprocess_glyphs`.
    PostprocessGlyphsFn postprocess_glyphs = nullptr;
    /// Port of `normalization_preference`.
    NormalizationMode normalization_preference = NormalizationMode::Auto;
    /// Port of `decompose`.
    DecomposeFn decompose = nullptr;
    /// Port of `compose`.
    ComposeFn compose = nullptr;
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
/// Port of `DUMBER_SHAPER`: the default shaper without mark zeroing or fallback
/// positioning, used when an AAT table does the work instead.
extern const OtShaper DUMBER_SHAPER;
extern const OtShaper HEBREW_SHAPER;
extern const OtShaper HANGUL_SHAPER;
extern const OtShaper THAI_SHAPER;
extern const OtShaper ARABIC_SHAPER;
extern const OtShaper INDIC_SHAPER;
extern const OtShaper KHMER_SHAPER;
extern const OtShaper MYANMAR_SHAPER;
extern const OtShaper MYANMAR_ZAWGYI_SHAPER;
extern const OtShaper UNIVERSAL_SHAPER;

/// Port of `hangul.rs`'s `collect_features_hangul`.
void collect_features_hangul(void* planner);

/// Port of `hangul.rs`'s `override_features_hangul`.
void override_features_hangul(void* planner);

/// Port of `arabic.rs`'s `collect_features` for the Arabic script itself.
void collect_features_arabic(void* planner);

/// Port of `hebrew.rs`'s `compose`: Hebrew presentation-form shaping on top of
/// Unicode composition.
[[nodiscard]] std::optional<uint32_t> hebrew_compose(
    const normalize::NormalizeContext& ctx, uint32_t a, uint32_t b);

/// Port of `hangul.rs`'s `preprocess_text_hangul`: chooses between a
/// syllable's precomposed, partially precomposed and fully decomposed forms,
/// and gives the resulting jamo their `ljmo`/`vjmo`/`tjmo` feature.
[[nodiscard]] std::optional<bool> preprocess_text_hangul(Buffer& buffer,
                                                         const ShaperFont& font);

/// Port of `hangul.rs`'s `preprocess_text` (the hook wrapper).
[[nodiscard]] bool preprocess_text_hangul_hook(const ShapePlan& plan, const ShaperFont& font,
                                               Buffer& buffer);

/// Port of `thai.rs`'s `preprocess_text`: decomposes SARA AM into NIKHAHIT +
/// SARA AA and moves the NIKHAHIT back over the above-base marks, then runs the
/// private-use fallback when the font has no Thai GSUB.
///
/// `apply_pua_shaping` is Rust's `plan.script == THAI && !plan.ot_map.found_script(Gsub)`.
[[nodiscard]] std::optional<bool> thai_preprocess_text(Buffer& buffer,
                                                       const ShaperFont& font,
                                                       bool apply_pua_shaping);

/// Port of `thai.rs`'s `preprocess_text` (the hook wrapper), which computes
/// `apply_pua_shaping` from the plan.
[[nodiscard]] bool preprocess_text_thai(const ShapePlan& plan, const ShaperFont& font,
                                        Buffer& buffer);

/// Port of `arabic.rs`'s `arabic_joining`: assigns each glyph its shaping action
/// from its joining type and its neighbours'.
[[nodiscard]] bool arabic_joining(Buffer& buffer);

/// Port of `mongolian_variation_selectors`.
void mongolian_variation_selectors(Buffer& buffer);

/// Port of `reorder_marks_arabic`.
void reorder_marks_arabic(Buffer& buffer, size_t start, size_t end);

/// Port of `arabic.rs`'s `setup_masks_inner`.
void setup_masks_arabic(const ShapePlan& plan, Buffer& buffer);

/// Port of `indic.rs`'s `collect_features`.
void collect_features_indic(void* planner);

/// Port of `indic.rs`'s `override_features`.
void override_features_indic(void* planner);

/// Port of `indic.rs`'s `create_data`.
[[nodiscard]] std::shared_ptr<void> indic_create_data(const ShapePlan& plan);

/// Port of `indic.rs`'s `setup_masks`: allocates the category and position
/// variables and gives every glyph its Indic category and position.
void setup_masks_indic(const ShapePlan& plan, Buffer& buffer);

/// Port of the `PauseFn` type: `fn(&ShapePlan, &ShaperFont, &mut Buffer) -> Option<bool>`.
///
/// `nullopt` fails the buffer; `true` means "the pause may have changed the
/// glyphs" and refreshes the digest; `false` means it certainly did not.
using PauseFn = std::optional<bool> (*)(const ShapePlan& plan, const ShaperFont& font,
                                        Buffer& buffer);

/// Port of `indic.rs`'s `setup_syllables`, a GSUB pause.
[[nodiscard]] std::optional<bool> setup_syllables_indic(const ShapePlan& plan,
                                                        const ShaperFont& font, Buffer& buffer);

/// Port of `indic.rs`'s `initial_reordering`, a GSUB pause.
[[nodiscard]] std::optional<bool> initial_reordering_indic(const ShapePlan& plan,
                                                           const ShaperFont& font, Buffer& buffer);

/// Port of `indic.rs`'s `final_reordering`, a GSUB pause.
[[nodiscard]] std::optional<bool> final_reordering_indic(const ShapePlan& plan,
                                                         const ShaperFont& font, Buffer& buffer);

/// Port of `syllabic.rs`'s `syllabic_clear_var`, a GSUB pause.
[[nodiscard]] std::optional<bool> syllabic_clear_var(const ShapePlan& plan,
                                                     const ShaperFont& font, Buffer& buffer);

/// Port of `ArabicShapePlan`: the Arabic shaper's plan data.
///
/// Rust also carries a lazily built `fallback_plan` for the Syriac/Arabic
/// fallback shaper. That shaper is not ported (no corpus font needs it), so the
/// field is absent rather than stubbed.
struct ArabicShapePlan {
    /// One mask per `ARABIC_FEATURES` entry, plus a zero for `NONE`.
    std::array<Mask, 8> mask_array{};
    bool do_fallback = false;
    bool has_stch = false;
    /// Port of the `fallback_plan` cell: built on first use, because building
    /// asks the font for glyphs.
    std::optional<FallbackPlan> fallback_plan;
};

/// Port of `data_create_arabic`.
[[nodiscard]] std::shared_ptr<void> arabic_create_data(const ShapePlan& plan);

/// Port of `data_create_arabic` as a value, for `UniversalShapePlan` which embeds
/// an `ArabicShapePlan` when the script has Arabic joining.
[[nodiscard]] ArabicShapePlan arabic_shape_plan_for(const ShapePlan& plan);

/// Port of `setup_masks_inner`, which USE calls before it allocates its own
/// category byte.
void setup_masks_arabic_inner(const ArabicShapePlan& arabic_plan,
                              std::optional<Script> script, harfrust::Buffer& buffer);

/// Port of `record_stch`: after `stch` runs, mark what multiplied as a stretch
/// tile. Exposed so the recording itself can be tested.
[[nodiscard]] std::optional<bool> record_stch(const ShapePlan& plan, const ShaperFont& font,
                                              Buffer& buffer);

/// Port of `apply_stch`: the `stch` justification stretch, exposed so it can be
/// driven directly (no corpus font has the feature).
void apply_stch(const ShaperFont& font, Buffer& buffer);

/// Port of `categorize`: picks the shaper for a script.
///
/// `gsub_script` is the script tag the font's GSUB actually selected, which
/// several branches test: a font designed for `DFLT`/`latn` gets the default
/// shaper even in a script that has a dedicated one.
[[nodiscard]] const OtShaper& categorize(Script script, Direction direction,
                                         std::optional<Tag> gsub_script);

} // namespace harfrust::ot
