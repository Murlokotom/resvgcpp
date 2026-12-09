// Port of harfrust-0.16.1/src/ot/shaper/mod.rs (the non-declaration half):
// the shaper tables and `categorize`.

#include "ot/shaper/mod.hpp"

#include "ot/shaper/indic.hpp"
#include "ot/shaper/khmer.hpp"
#include "ot/shaper/myanmar.hpp"
#include "ot/shaper/use.hpp"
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
            return UNIVERSAL_SHAPER;
        }
        return INDIC_SHAPER;
    }

    if (script == Script::KHMER) return KHMER_SHAPER;

    // https://github.com/harfbuzz/harfbuzz/issues/1162
    if (script == Script::MYANMAR_ZAWGYI) return MYANMAR_ZAWGYI_SHAPER;

    if (script == Script::MYANMAR) {
        // A font designed for DFLT/latn gets the default shaper; so does one
        // tagged `mymr`, which predates the Myanmar shaping spec (that uses
        // `mym2`). Otherwise the Myanmar shaper.
        const bool mymr = gsub_script == std::optional<Tag>(tag_from_bytes('m', 'y', 'm', 'r'));
        if (is_default_or_latin || mymr) return DEFAULT_SHAPER;
        return MYANMAR_SHAPER;
    }

    // The big alternation: every script that appertains to USE. A DFLT/latn
    // font still gets the default shaper; otherwise the universal one.
    const bool is_use = script == Script::TIBETAN ||
                          script == Script::MONGOLIAN ||
                          script == Script::SINHALA ||
                          script == Script::BUHID ||
                          script == Script::HANUNOO ||
                          script == Script::TAGALOG ||
                          script == Script::TAGBANWA ||
                          script == Script::LIMBU ||
                          script == Script::TAI_LE ||
                          script == Script::BUGINESE ||
                          script == Script::KHAROSHTHI ||
                          script == Script::SYLOTI_NAGRI ||
                          script == Script::TIFINAGH ||
                          script == Script::BALINESE ||
                          script == Script::NKO ||
                          script == Script::PHAGS_PA ||
                          script == Script::CHAM ||
                          script == Script::KAYAH_LI ||
                          script == Script::LEPCHA ||
                          script == Script::REJANG ||
                          script == Script::SAURASHTRA ||
                          script == Script::SUNDANESE ||
                          script == Script::EGYPTIAN_HIEROGLYPHS ||
                          script == Script::JAVANESE ||
                          script == Script::KAITHI ||
                          script == Script::MEETEI_MAYEK ||
                          script == Script::TAI_THAM ||
                          script == Script::TAI_VIET ||
                          script == Script::BATAK ||
                          script == Script::BRAHMI ||
                          script == Script::MANDAIC ||
                          script == Script::CHAKMA ||
                          script == Script::MIAO ||
                          script == Script::SHARADA ||
                          script == Script::TAKRI ||
                          script == Script::DUPLOYAN ||
                          script == Script::GRANTHA ||
                          script == Script::KHOJKI ||
                          script == Script::KHUDAWADI ||
                          script == Script::MAHAJANI ||
                          script == Script::MANICHAEAN ||
                          script == Script::MODI ||
                          script == Script::PAHAWH_HMONG ||
                          script == Script::PSALTER_PAHLAVI ||
                          script == Script::SIDDHAM ||
                          script == Script::TIRHUTA ||
                          script == Script::AHOM ||
                          script == Script::MULTANI ||
                          script == Script::ADLAM ||
                          script == Script::BHAIKSUKI ||
                          script == Script::MARCHEN ||
                          script == Script::NEWA ||
                          script == Script::MASARAM_GONDI ||
                          script == Script::SOYOMBO ||
                          script == Script::ZANABAZAR_SQUARE ||
                          script == Script::DOGRA ||
                          script == Script::GUNJALA_GONDI ||
                          script == Script::HANIFI_ROHINGYA ||
                          script == Script::MAKASAR ||
                          script == Script::MEDEFAIDRIN ||
                          script == Script::OLD_SOGDIAN ||
                          script == Script::SOGDIAN ||
                          script == Script::ELYMAIC ||
                          script == Script::NANDINAGARI ||
                          script == Script::NYIAKENG_PUACHUE_HMONG ||
                          script == Script::WANCHO ||
                          script == Script::CHORASMIAN ||
                          script == Script::DIVES_AKURU ||
                          script == Script::KHITAN_SMALL_SCRIPT ||
                          script == Script::YEZIDI ||
                          script == Script::CYPRO_MINOAN ||
                          script == Script::OLD_UYGHUR ||
                          script == Script::TANGSA ||
                          script == Script::TOTO ||
                          script == Script::VITHKUQI ||
                          script == Script::KAWI ||
                          script == Script::NAG_MUNDARI ||
                          script == Script::GARAY ||
                          script == Script::GURUNG_KHEMA ||
                          script == Script::KIRAT_RAI ||
                          script == Script::OL_ONAL ||
                          script == Script::SUNUWAR ||
                          script == Script::TODHRI ||
                          script == Script::TULU_TIGALARI ||
                          script == Script::BERIA_ERFE ||
                          script == Script::SIDETIC ||
                          script == Script::TAI_YO ||
                          script == Script::TOLONG_SIKI ||
                          script == Script::JURCHEN ||
                          script == Script::PROTO_CUNEIFORM ||
                          script == Script::SEAL;
    if (is_use && !is_default_or_latin) return UNIVERSAL_SHAPER;

    return DEFAULT_SHAPER;
}

} // namespace harfrust::ot
