// Port of harfrust-0.16.1/src/ot/shaper/mod.rs (the non-declaration half):
// the shaper tables and `categorize`.

#include "ot/shaper/mod.hpp"

#include "ot/shaper/indic.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

/// Port of `DEFAULT_SHAPER`.
const OtShaper DEFAULT_SHAPER{
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::Auto,
    .setup_masks = nullptr,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::ByGdefLate,
    .fallback_position = true,
};

/// Port of `INDIC_SHAPER`.
const OtShaper INDIC_SHAPER{
    .collect_features = collect_features_indic,
    .override_features = override_features_indic,
    .create_data = indic_create_data,
    .preprocess_text = preprocess_text_indic,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::ComposedDiacriticsNoShortCircuit,
    .decompose = decompose_indic,
    .compose = compose_indic,
    .setup_masks = setup_masks_indic,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::None,
    .fallback_position = false,
};

/// Port of `DUMBER_SHAPER`: same as default but no mark advance zeroing and no
/// fallback positioning.
const OtShaper DUMBER_SHAPER{
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::Auto,
    .setup_masks = nullptr,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::None,
    .fallback_position = false,
};

namespace {

/// Port of `Tag::default_script()`: `DFLT`.
constexpr Tag default_script() { return tag_from_bytes('D', 'F', 'L', 'T'); }

} // namespace

const OtShaper& categorize(Script script, Direction direction,
                           std::optional<Tag> gsub_script) {
    // The Rust match is one long alternation; the port keeps the same order and
    // the same three fallbacks (DFLT, latn, and the "indy3" tag test).
    const bool is_default_or_latin =
        gsub_script == std::optional<Tag>(default_script()) ||
        gsub_script == std::optional<Tag>(tag_from_bytes('l', 'a', 't', 'n'));

    // Arabic and Syriac: use the Arabic shaper even without an OT script tag,
    // because Arabic has fallback shaping; only for horizontal layout.
    if (script == Script::ARABIC || script == Script::SYRIAC) {
        if ((gsub_script != std::optional<Tag>(default_script()) ||
             script == Script::ARABIC) &&
            is_horizontal(direction)) {
            return ARABIC_SHAPER;
        }
        return DEFAULT_SHAPER;
    }

    if (script == Script::THAI || script == Script::LAO) {
        return THAI_SHAPER;
    }

    if (script == Script::HANGUL) return HANGUL_SHAPER;

    if (script == Script::HEBREW) return HEBREW_SHAPER;

    // Indic scripts: default for a DFLT/latn font, USE for an "indy3" tag,
    // otherwise the Indic shaper.
    const bool is_indic = script == Script::BENGALI || script == Script::DEVANAGARI ||
                          script == Script::GUJARATI || script == Script::GURMUKHI ||
                          script == Script::KANNADA || script == Script::MALAYALAM ||
                          script == Script::ORIYA || script == Script::TAMIL ||
                          script == Script::TELUGU;
    if (is_indic) {
        // A font designed for `DFLT`/`latn` gets the default shaper; an `indy3`
        // tag goes to USE; otherwise the Indic shaper.
        if (is_default_or_latin) return DEFAULT_SHAPER;
        if (gsub_script.has_value() && gsub_script->to_be_bytes()[3] == '3') {
            // Upstream: `&use_::UNIVERSAL_SHAPER`. Not ported, so this stays on
            // the default, which the port's USE branch already does.
            return DEFAULT_SHAPER;
        }
        return INDIC_SHAPER;
    }

    if (script == Script::KHMER) return DEFAULT_SHAPER;
    if (script == Script::MYANMAR_ZAWGYI) return DEFAULT_SHAPER;
    if (script == Script::MYANMAR) {
        const bool mymr = gsub_script == std::optional<Tag>(tag_from_bytes('m', 'y', 'm', 'r'));
        if (is_default_or_latin || mymr) return DEFAULT_SHAPER;
        return DEFAULT_SHAPER;
    }

    // Every remaining script in the big alternation uses USE when the font is
    // not DFLT/latn. The port has no USE shaper yet, so they all fall through
    // to the default; the branch is kept so the shape of `categorize` matches.
    if (!is_default_or_latin) {
        // A script that appertains to USE. Not ported: DEFAULT.
    }
    return DEFAULT_SHAPER;
}

} // namespace harfrust::ot
