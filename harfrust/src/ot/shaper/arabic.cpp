// Port of harfrust-0.16.1/src/ot/shaper/arabic.rs, the parts that do not need
// the plan: the joining state machine, the Mongolian variation selectors and
// the mark reordering.
//
// The joining machine is the heart of Arabic shaping: it walks the run, tracks
// which form each letter takes (isolated, initial, medial, final) based on its
// joining type and its neighbour's, and records that on the glyph so
// `setup_masks` can enable `isol`/`fina`/`medi`/`init` per glyph. The pre- and
// post-context join in too, which is what makes a run spliced out of a longer
// text shape the same as the text would have.

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "arabic_table.hpp"
#include "buffer_glyph.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "tag.hpp"
#include "shaper_font.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

/// Port of `ArabicJoiningType`.
enum class ArabicJoiningType : uint8_t {
    U = 0,
    L = 1,
    R = 2,
    D = 3,
    /// `GroupAlaph`: Syriac Alaph.
    GroupAlaph = 4,
    /// `GroupDalathRish`: Syriac Dalath and Rish.
    GroupDalathRish = 5,
    T = 6,
    /// Use the general category to choose between U and T.
    X = 7,
};

/// Port of `arabic_action`.
namespace arabic_action {
inline constexpr uint8_t ISOL = 0;
inline constexpr uint8_t FINA = 1;
inline constexpr uint8_t FIN2 = 2;
inline constexpr uint8_t FIN3 = 3;
inline constexpr uint8_t MEDI = 4;
inline constexpr uint8_t MED2 = 5;
inline constexpr uint8_t INIT = 6;
inline constexpr uint8_t NONE = 7;

// The same byte is reused for other things.
inline constexpr uint8_t STRETCHING_FIXED = 8;
inline constexpr uint8_t STRETCHING_REPEATING = 9;

constexpr bool is_stch(uint8_t n) {
    return n == STRETCHING_FIXED || n == STRETCHING_REPEATING;
}
} // namespace arabic_action

namespace {

/// Port of `is_word_category`: the general categories that count as "word" for
/// the joining machine's neighbour.
bool is_word_category(unicode::GeneralCategory gc) {
    using unicode::GeneralCategory;
    const uint32_t mask = GeneralCategory::UNASSIGNED.flag_unsafe() |
                          GeneralCategory::PRIVATE_USE.flag_unsafe() |
                          GeneralCategory::MODIFIER_LETTER.flag_unsafe() |
                          GeneralCategory::OTHER_LETTER.flag_unsafe() |
                          GeneralCategory::SPACING_MARK.flag_unsafe() |
                          GeneralCategory::ENCLOSING_MARK.flag_unsafe() |
                          GeneralCategory::NON_SPACING_MARK.flag_unsafe() |
                          GeneralCategory::DECIMAL_NUMBER.flag_unsafe() |
                          GeneralCategory::LETTER_NUMBER.flag_unsafe() |
                          GeneralCategory::OTHER_NUMBER.flag_unsafe() |
                          GeneralCategory::CURRENCY_SYMBOL.flag_unsafe() |
                          GeneralCategory::MODIFIER_SYMBOL.flag_unsafe() |
                          GeneralCategory::MATH_SYMBOL.flag_unsafe() |
                          GeneralCategory::OTHER_SYMBOL.flag_unsafe();
    return (gc.flag_unsafe() & mask) != 0;
}

/// Port of `get_joining_type`.
ArabicJoiningType get_joining_type(uint32_t u, unicode::GeneralCategory gc) {
    const auto j_type =
        ArabicJoiningType(arabic_table::arabic_joining_joining_type_u8(u));
    if (j_type != ArabicJoiningType::X) return j_type;

    const uint32_t ok = gc.flag_unsafe() |
                        (unicode::GeneralCategory::NON_SPACING_MARK.flag_unsafe() |
                         unicode::GeneralCategory::ENCLOSING_MARK.flag_unsafe() |
                         unicode::GeneralCategory::FORMAT.flag_unsafe());
    (void)ok;
    const uint32_t marks = unicode::GeneralCategory::NON_SPACING_MARK.flag_unsafe() |
                           unicode::GeneralCategory::ENCLOSING_MARK.flag_unsafe() |
                           unicode::GeneralCategory::FORMAT.flag_unsafe();
    return (gc.flag_unsafe() & marks) != 0 ? ArabicJoiningType::T : ArabicJoiningType::U;
}

/// Port of `STATE_TABLE`: six states, six joining types, and the
/// (prev_action, this_action, next_state) triple for each. Transcribed.
struct StateEntry {
    uint8_t prev_action;
    uint8_t this_action;
    uint16_t next_state;
};

constexpr std::array<std::array<StateEntry, 6>, 7> STATE_TABLE = {{
    // State 0: prev was U, not willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::NONE, arabic_action::ISOL, 1},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::NONE, arabic_action::ISOL, 1},
        {arabic_action::NONE, arabic_action::ISOL, 6},
    }},
    // State 1: prev was R or ISOL/ALAPH, not willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::NONE, arabic_action::ISOL, 1},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::NONE, arabic_action::FIN2, 5},
        {arabic_action::NONE, arabic_action::ISOL, 6},
    }},
    // State 2: prev was D/L in ISOL form, willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::INIT, arabic_action::FINA, 1},
        {arabic_action::INIT, arabic_action::FINA, 3},
        {arabic_action::INIT, arabic_action::FINA, 4},
        {arabic_action::INIT, arabic_action::FINA, 6},
    }},
    // State 3: prev was D in FINA form, willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::MEDI, arabic_action::FINA, 1},
        {arabic_action::MEDI, arabic_action::FINA, 3},
        {arabic_action::MEDI, arabic_action::FINA, 4},
        {arabic_action::MEDI, arabic_action::FINA, 6},
    }},
    // State 4: prev was FINA ALAPH, not willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::MED2, arabic_action::ISOL, 1},
        {arabic_action::MED2, arabic_action::ISOL, 2},
        {arabic_action::MED2, arabic_action::FIN2, 5},
        {arabic_action::MED2, arabic_action::ISOL, 6},
    }},
    // State 5: prev was FIN2/FIN3 ALAPH, not willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::ISOL, arabic_action::ISOL, 1},
        {arabic_action::ISOL, arabic_action::ISOL, 2},
        {arabic_action::ISOL, arabic_action::FIN2, 5},
        {arabic_action::ISOL, arabic_action::ISOL, 6},
    }},
    // State 6: prev was DALATH/RISH, not willing to join.
    {{
        {arabic_action::NONE, arabic_action::NONE, 0},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::NONE, arabic_action::ISOL, 1},
        {arabic_action::NONE, arabic_action::ISOL, 2},
        {arabic_action::NONE, arabic_action::FIN3, 5},
        {arabic_action::NONE, arabic_action::ISOL, 6},
    }},
}};

} // namespace

/// Port of `arabic_joining`: assigns each glyph its shaping action.
bool arabic_joining(Buffer& buffer) {
    std::optional<size_t> prev;
    size_t state = 0;

    // Check the pre-context.
    const size_t pre_len = std::min(buffer.context_len(0), Buffer::CONTEXT_LENGTH);
    for (size_t k = 0; k < pre_len; ++k) {
        const uint32_t c = buffer.context(0, k);
        const auto this_type = get_joining_type(c, unicode::char_ext::general_category(c));
        if (this_type == ArabicJoiningType::T) continue;
        state = STATE_TABLE[state][size_t(this_type)].next_state;
        break;
    }

    for (size_t i = 0; i < buffer.len(); ++i) {
        if (i >= buffer.glyph_infos().size()) return false;
        GlyphInfo& info = buffer.glyph_infos_mut()[i];
        const auto this_type =
            get_joining_type(info.glyph_id, info.general_category());
        if (this_type == ArabicJoiningType::T) {
            info.set_arabic_shaping_action(arabic_action::NONE);
            continue;
        }

        const StateEntry& entry = STATE_TABLE[state][size_t(this_type)];
        if (entry.prev_action != arabic_action::NONE && prev.has_value()) {
            buffer.glyph_infos_mut()[*prev].set_arabic_shaping_action(entry.prev_action);
            buffer.safe_to_insert_tatweel(*prev, i + 1);
        } else {
            // States that have a possible prev_action.
            if (prev.has_value()) {
                if (this_type >= ArabicJoiningType::R || (state >= 2 && state <= 5)) {
                    buffer.unsafe_to_concat(*prev, i + 1);
                }
            } else {
                if (this_type >= ArabicJoiningType::R) {
                    buffer.unsafe_to_concat_from_outbuffer(0, i + 1);
                }
            }
        }

        buffer.glyph_infos_mut()[i].set_arabic_shaping_action(entry.this_action);

        prev = i;
        state = entry.next_state;
    }

    // Copied so the buffer can be updated while walking it.
    const size_t post_len = std::min(buffer.context_len(1), Buffer::CONTEXT_LENGTH);
    for (size_t k = 0; k < post_len; ++k) {
        const uint32_t c = buffer.context(1, k);
        const auto this_type = get_joining_type(c, unicode::char_ext::general_category(c));
        if (this_type == ArabicJoiningType::T) continue;

        const StateEntry& entry = STATE_TABLE[state][size_t(this_type)];
        if (entry.prev_action != arabic_action::NONE && prev.has_value()) {
            buffer.glyph_infos_mut()[*prev].set_arabic_shaping_action(entry.prev_action);
            buffer.safe_to_insert_tatweel(*prev, buffer.len());
        } else if (state >= 2 && state <= 5) {
            if (prev.has_value()) buffer.unsafe_to_concat(*prev, buffer.len());
        }
        break;
    }
    return true;
}

/// Port of `mongolian_variation_selectors`: copies the shaping action from each
/// base to the Mongolian free variation selectors that follow it.
void mongolian_variation_selectors(Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    if (infos.empty()) return;
    uint8_t action = infos[0].get_arabic_shaping_action();
    for (size_t i = 1; i < infos.size(); ++i) {
        const uint32_t u = infos[i].glyph_id;
        if ((u >= 0x180B && u <= 0x180D) || u == 0x180F) {
            infos[i].set_arabic_shaping_action(action);
        }
        action = infos[i].get_arabic_shaping_action();
    }
}

namespace {

/// Port of `MODIFIER_COMBINING_MARKS`.
constexpr std::array<uint32_t, 14> MODIFIER_COMBINING_MARKS = {{
    0x0654,  // ARABIC HAMZA ABOVE
    0x0655,  // ARABIC HAMZA BELOW
    0x0658,  // ARABIC MARK NOON GHUNNA
    0x06DC,  // ARABIC SMALL HIGH SEEN
    0x06E3,  // ARABIC SMALL LOW SEEN
    0x06E7,  // ARABIC SMALL HIGH YEH
    0x06E8,  // ARABIC SMALL HIGH NOON
    0x08CA,  // ARABIC SMALL HIGH FARSI YEH
    0x08CB,  // ARABIC SMALL HIGH YEH BARREE WITH TWO DOTS BELOW
    0x08CD,  // ARABIC SMALL HIGH ZAH
    0x08CE,  // ARABIC LARGE ROUND DOT ABOVE
    0x08CF,  // ARABIC LARGE ROUND DOT BELOW
    0x08D3,  // ARABIC SMALL LOW WAW
    0x08F3,  // ARABIC SMALL HIGH WAW
}};

/// Port of `MODIFIER_COMBINING_MARKS.contains(&glyph)`.
[[nodiscard]] bool is_modifier_combining_mark(uint32_t glyph) {
    return std::find(MODIFIER_COMBINING_MARKS.begin(), MODIFIER_COMBINING_MARKS.end(), glyph) !=
           MODIFIER_COMBINING_MARKS.end();
}

/// Port of `reorder_modifier_combining_marks`: move a run of modifier
/// combining marks to the front of its combining-class block, and renumber the
/// classes so the sequence stays sorted.
///
/// The renumbering (220 -> 22, 230 -> 26) is not cosmetic: the normaliser's
/// CGJ handling relies on a mark sequence having increasing classes even after
/// this reordering. Fallback mark positioning folds the small values back.
void reorder_modifier_combining_marks(Buffer& buffer, size_t start, size_t end) {
    auto& infos = buffer.glyph_infos_mut();
    if (start >= end || end > infos.size()) return;

    size_t i = start;
    for (const uint8_t cc : {uint8_t(220), uint8_t(230)}) {
        while (i < end && infos[i].modified_combining_class() < cc) i += 1;
        if (i == end) break;
        if (infos[i].modified_combining_class() > cc) continue;

        size_t j = i;
        while (j < end) {
            const GlyphInfo& info = infos[j];
            if (info.modified_combining_class() != cc ||
                !is_modifier_combining_mark(info.glyph_id)) {
                break;
            }
            j += 1;
        }

        if (i == j) continue;

        // Shift it! `rotate_left(i - start)` over `start..j`.
        buffer.merge_clusters(start, j);
        auto& out = buffer.glyph_infos_mut();
        if (j > out.size()) return;
        std::rotate(out.begin() + static_cast<ptrdiff_t>(start),
                    out.begin() + static_cast<ptrdiff_t>(i),
                    out.begin() + static_cast<ptrdiff_t>(j));

        // Renumber CC such that the reordered sequence is still sorted.
        //
        // 22 and 26 are chosen because they are smaller than all Arabic
        // categories, and are folded back to 220/230 respectively during
        // fallback mark positioning.
        const size_t new_start = start + j - i;
        const uint8_t new_cc = cc == 220 ? unicode::modified_combining_class::CCC22
                                         : unicode::modified_combining_class::CCC26;
        for (size_t k = start; k < new_start; ++k) {
            out[k].set_modified_combining_class(new_cc);
        }

        start = new_start;
        i = j;
    }
}

} // namespace

/// Port of `reorder_marks_arabic`.
void reorder_marks_arabic(Buffer& buffer, size_t start, size_t end) {
    reorder_modifier_combining_marks(buffer, start, end);
}

/// Port of `deallocate_buffer_var`: the shaping action is not needed after the
/// joining features have been applied.
std::optional<bool> deallocate_buffer_var(const harfrust::ShapePlan& /*plan*/,
                                          const ShaperFont& /*font*/, Buffer& /*buffer*/) {
    return false;
}

/// Port of `record_stch`: after `stch` ran, anything that multiplied is a
/// stretch tile, and how it stretches depends on whether it multiplied into an
/// odd or even count of components.
std::optional<bool> record_stch(const harfrust::ShapePlan& plan, const ShaperFont& /*font*/,
                                Buffer& buffer) {
    if (plan.data == nullptr) return false;

    bool has_stch = false;
    for (GlyphInfo& info : buffer.info_slice_mut()) {
        if (info.multiplied()) {
            const uint8_t comp = (info.lig_comp() % 2 != 0) ? arabic_action::STRETCHING_REPEATING
                                                            : arabic_action::STRETCHING_FIXED;
            info.set_arabic_shaping_action(comp);
            has_stch = true;
        }
    }

    if (has_stch) buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_ARABIC_HAS_STCH);
    return false;
}

/// Port of `ARABIC_FEATURES`.
constexpr std::array<harfrust::Tag, 7> ARABIC_FEATURES = {
    harfrust::Tag::from_bytes("isol"), harfrust::Tag::from_bytes("fina"), harfrust::Tag::from_bytes("fin2"),
    harfrust::Tag::from_bytes("fin3"), harfrust::Tag::from_bytes("medi"), harfrust::Tag::from_bytes("med2"),
    harfrust::Tag::from_bytes("init"),
};

/// Port of `feature_is_syriac`.
constexpr bool feature_is_syriac(harfrust::Tag tag) {
    return tag.value == harfrust::Tag::from_bytes("fin2").value ||
           tag.value == harfrust::Tag::from_bytes("fin3").value ||
           tag.value == harfrust::Tag::from_bytes("med2").value;
}

/// Port of `arabic.rs`'s `collect_features`, for Arabic.
///
/// The Syriac branch of the same function is not ported: no corpus font is
/// Syriac, and it needs the Syriac fallback shaper. A Syriac run therefore gets
/// this feature set, which differs only in that the joining features are marked
/// as having no Arabic fallback.
void collect_features_arabic(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);
    using namespace feature_flags;

    // `stch` is enabled first, and a pause records what it stretched: the
    // subtending marks use it as well as Syriac, so it is generic.
    planner.ot_map.enable_feature(harfrust::Tag::from_bytes("stch"), F_NONE, 1);
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(record_stch));

    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("ccmp"), F_MANUAL_ZWJ, 1);
    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("locl"), F_MANUAL_ZWJ, 1);

    planner.ot_map.add_gsub_pause(nullptr);

    for (const Tag feature : ARABIC_FEATURES) {
        const bool has_fallback = planner.script.has_value() &&
                                  *planner.script == Script::ARABIC &&
                                  !feature_is_syriac(feature);
        const uint32_t flags = has_fallback ? F_HAS_FALLBACK : F_NONE;
        planner.ot_map.add_feature(feature, F_MANUAL_ZWJ | flags, 1);
        planner.ot_map.add_gsub_pause(nullptr);
    }
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(deallocate_buffer_var));

    // Unicode says a ZWNJ means "don't ligate"; in Arabic a ZWJ should too, so
    // the ligating features run as MANUAL_ZWJ.
    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("rlig"), F_MANUAL_ZWJ | F_HAS_FALLBACK, 1);

    if (planner.script.has_value() && *planner.script == Script::ARABIC) {
        // The Syriac fallback shaper is not ported; for an Arabic run the
        // pause is where that fallback would run, and its plan is what decides
        // whether it does anything.
        planner.ot_map.add_gsub_pause(nullptr);
    }

    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("calt"), F_MANUAL_ZWJ, 1);
    if (!planner.ot_map.has_feature(harfrust::Tag::from_bytes("rclt"))) {
        planner.ot_map.add_gsub_pause(nullptr);
    }

    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("liga"), F_MANUAL_ZWJ, 1);
    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("clig"), F_MANUAL_ZWJ, 1);
    planner.ot_map
        .enable_feature(harfrust::Tag::from_bytes("mset"), F_MANUAL_ZWJ, 1);
}

/// Port of `setup_masks_inner`: run the joining machine, then give every glyph
/// the mask of the form it took.
///
/// Rust reads `ArabicShapePlan::mask_array` (one mask per joining action, plus a
/// zero for NONE) from the plan's data. The port reads the same four masks from
/// the compiled map, which is what `data_create_arabic` fills the array from.
void setup_masks_arabic(const harfrust::ShapePlan& plan, Buffer& buffer) {
    if (!arabic_joining(buffer)) buffer.index_failed();

    if (plan.script.has_value() && *plan.script == Script::MONGOLIAN) {
        mongolian_variation_selectors(buffer);
    }

    // `arabic_action` is 0..=6 for the seven features and 7 for NONE; the array
    // is `[isol, fina, fin2, fin3, medi, med2, init, 0]`.
    const harfrust::Tag tags[7] = {
        harfrust::Tag::from_bytes("isol"), harfrust::Tag::from_bytes("fina"),
        harfrust::Tag::from_bytes("fin2"), harfrust::Tag::from_bytes("fin3"),
        harfrust::Tag::from_bytes("medi"), harfrust::Tag::from_bytes("med2"),
        harfrust::Tag::from_bytes("init"),
    };
    ot::Mask mask_array[8] = {};
    for (size_t i = 0; i < 7; ++i) mask_array[i] = plan.ot_map.get_1_mask(tags[i]);
    mask_array[7] = 0;

    for (GlyphInfo& info : buffer.info_slice_mut()) {
        info.mask |= mask_array[info.get_arabic_shaping_action() & 7];
    }
}

/// Port of `ARABIC_SHAPER`.
///
/// `setup_masks` runs the joining machine and gives each glyph the mask of the
/// form it took; `reorder_marks` moves modifier combining marks to the front of
/// their class block. `create_data` (the Syriac fallback plan) and the `stch`
/// postprocess are not ported; they stay absent so `shape()` cannot call a hook
/// that does nothing.
const OtShaper ARABIC_SHAPER{
    .collect_features = collect_features_arabic,
    .override_features = nullptr,
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::Auto,
    .setup_masks = setup_masks_arabic,
    .gpos_tag = std::nullopt,
    .reorder_marks = reorder_marks_arabic,
    .zero_width_marks = ZeroWidthMarks::ByGdefLate,
    .fallback_position = true,
};

} // namespace harfrust::ot
