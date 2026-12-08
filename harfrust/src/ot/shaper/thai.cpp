// Port of harfrust-0.16.1/src/ot/shaper/thai.rs
//
// Two things happen here. First SARA AM is always decomposed into NIKHAHIT +
// SARA AA with the NIKHAHIT moved back over the above-base marks, because that
// reordering is needed even when the font has Thai OpenType tables. Then, only
// when the font has no Thai GSUB, the classic PUA fallback runs: two tiny state
// machines decide whether a mark is shifted down, left or down-left, or whether
// the base drops its descender, and the glyph becomes a private-use codepoint
// the old fonts expect.

#include <array>
#include <cstdint>
#include <optional>

#include "buffer_glyph.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

namespace {

/// Port of `Consonant`.
enum class Consonant : uint8_t { NC = 0, AC, RC, DC, NotConsonant };

/// Port of `get_consonant_type`.
constexpr Consonant get_consonant_type(uint32_t u) {
    if (u == 0x0E1B || u == 0x0E1D || u == 0x0E1F) return Consonant::AC;
    if (u == 0x0E0D || u == 0x0E10) return Consonant::RC;
    if (u == 0x0E0E || u == 0x0E0F) return Consonant::DC;
    if (u >= 0x0E01 && u <= 0x0E2E) return Consonant::NC;
    return Consonant::NotConsonant;
}

/// Port of `Mark`.
enum class Mark : uint8_t { AV = 0, BV, T, NotMark };

/// Port of `get_mark_type`.
constexpr Mark get_mark_type(uint32_t u) {
    if (u == 0x0E31 || (u >= 0x0E34 && u <= 0x0E37) || u == 0x0E47 ||
        (u >= 0x0E4D && u <= 0x0E4E)) {
        return Mark::AV;
    }
    if (u >= 0x0E38 && u <= 0x0E3A) return Mark::BV;
    if (u >= 0x0E48 && u <= 0x0E4C) return Mark::T;
    return Mark::NotMark;
}

/// Port of `Action`.
enum class Action : uint8_t {
    NOP,
    /// Shift combining-mark down.
    SD,
    /// Shift combining-mark left.
    SL,
    /// Shift combining-mark down-left.
    SDL,
    /// Remove descender from base.
    RD,
};

/// Port of `PuaMapping`.
struct PuaMapping {
    uint16_t u;
    uint16_t win_pua;
    uint16_t mac_pua;
};

/// Port of each mapping table; the trailing all-zero sentinel in Rust is omitted
/// because the loop below is bounded by the array instead.
constexpr std::array<PuaMapping, 8> SD_MAPPINGS = {{
    {0x0E48, 0xF70A, 0xF88B},  // MAI EK
    {0x0E49, 0xF70B, 0xF88E},  // MAI THO
    {0x0E4A, 0xF70C, 0xF891},  // MAI TRI
    {0x0E4B, 0xF70D, 0xF894},  // MAI CHATTAWA
    {0x0E4C, 0xF70E, 0xF897},  // THANTHAKHAT
    {0x0E38, 0xF718, 0xF89B},  // SARA U
    {0x0E39, 0xF719, 0xF89C},  // SARA UU
    {0x0E3A, 0xF71A, 0xF89D},  // PHINTHU
}};

constexpr std::array<PuaMapping, 5> SDL_MAPPINGS = {{
    {0x0E48, 0xF705, 0xF88C},  // MAI EK
    {0x0E49, 0xF706, 0xF88F},  // MAI THO
    {0x0E4A, 0xF707, 0xF892},  // MAI TRI
    {0x0E4B, 0xF708, 0xF895},  // MAI CHATTAWA
    {0x0E4C, 0xF709, 0xF898},  // THANTHAKHAT
}};

constexpr std::array<PuaMapping, 12> SL_MAPPINGS = {{
    {0x0E48, 0xF713, 0xF88A},  // MAI EK
    {0x0E49, 0xF714, 0xF88D},  // MAI THO
    {0x0E4A, 0xF715, 0xF890},  // MAI TRI
    {0x0E4B, 0xF716, 0xF893},  // MAI CHATTAWA
    {0x0E4C, 0xF717, 0xF896},  // THANTHAKHAT
    {0x0E31, 0xF710, 0xF884},  // MAI HAN-AKAT
    {0x0E34, 0xF701, 0xF885},  // SARA I
    {0x0E35, 0xF702, 0xF886},  // SARA II
    {0x0E36, 0xF703, 0xF887},  // SARA UE
    {0x0E37, 0xF704, 0xF888},  // SARA UEE
    {0x0E47, 0xF712, 0xF889},  // MAITAIKHU
    {0x0E4D, 0xF711, 0xF899},  // NIKHAHIT
}};

constexpr std::array<PuaMapping, 2> RD_MAPPINGS = {{
    {0x0E0D, 0xF70F, 0xF89A},  // YO YING
    {0x0E10, 0xF700, 0xF89E},  // THO THAN
}};

/// Port of `pua_shape`: the private-use codepoint for `u`, preferring the
/// Windows mapping and falling back to the Mac one, or `u` unchanged.
uint32_t pua_shape(uint32_t u, Action action, const ShaperFont& font) {
    const PuaMapping* begin = nullptr;
    size_t count = 0;
    switch (action) {
        case Action::NOP: return u;
        case Action::SD:
            begin = SD_MAPPINGS.data();
            count = SD_MAPPINGS.size();
            break;
        case Action::SL:
            begin = SL_MAPPINGS.data();
            count = SL_MAPPINGS.size();
            break;
        case Action::SDL:
            begin = SDL_MAPPINGS.data();
            count = SDL_MAPPINGS.size();
            break;
        case Action::RD:
            begin = RD_MAPPINGS.data();
            count = RD_MAPPINGS.size();
            break;
    }

    for (size_t i = 0; i < count; ++i) {
        const PuaMapping& m = begin[i];
        if (m.u == u) {
            if (font.nominal_glyph(m.win_pua).has_value()) return m.win_pua;
            if (font.nominal_glyph(m.mac_pua).has_value()) return m.mac_pua;
            break;
        }
    }
    return u;
}

/// Port of `AboveState`.
enum class AboveState : uint8_t { T0 = 0, T1, T2, T3 };

/// Port of `ABOVE_START_STATE`, indexed by `Consonant`.
constexpr std::array<AboveState, 5> ABOVE_START_STATE = {
    AboveState::T0,  // NC
    AboveState::T1,  // AC
    AboveState::T0,  // RC
    AboveState::T0,  // DC
    AboveState::T3,  // NotConsonant
};

/// Port of `AboveStateMachineEdge`.
struct AboveStateMachineEdge {
    Action action;
    AboveState next_state;
};

/// Port of `ABOVE_STATE_MACHINE`, indexed by state then `Mark`.
constexpr std::array<std::array<AboveStateMachineEdge, 3>, 4> ABOVE_STATE_MACHINE = {{
    //                     AV                                    BV                                    T
    {{
        {Action::NOP, AboveState::T3},
        {Action::NOP, AboveState::T0},
        {Action::SD, AboveState::T3},
    }},
    {{
        {Action::SL, AboveState::T2},
        {Action::NOP, AboveState::T1},
        {Action::SDL, AboveState::T2},
    }},
    {{
        {Action::NOP, AboveState::T3},
        {Action::NOP, AboveState::T2},
        {Action::SL, AboveState::T3},
    }},
    {{
        {Action::NOP, AboveState::T3},
        {Action::NOP, AboveState::T3},
        {Action::NOP, AboveState::T3},
    }},
}};

/// Port of `BelowState`.
enum class BelowState : uint8_t {
    /// No descender.
    B0 = 0,
    /// Removable descender.
    B1,
    /// Strict descender.
    B2,
};

/// Port of `BELOW_START_STATE`.
constexpr std::array<BelowState, 5> BELOW_START_STATE = {
    BelowState::B0,  // NC
    BelowState::B0,  // AC
    BelowState::B1,  // RC
    BelowState::B2,  // DC
    BelowState::B2,  // NotConsonant
};

/// Port of `BelowStateMachineEdge`.
struct BelowStateMachineEdge {
    Action action;
    BelowState next_state;
};

/// Port of `BELOW_STATE_MACHINE`.
constexpr std::array<std::array<BelowStateMachineEdge, 3>, 3> BELOW_STATE_MACHINE = {{
    {{
        {Action::NOP, BelowState::B0},
        {Action::NOP, BelowState::B2},
        {Action::NOP, BelowState::B0},
    }},
    {{
        {Action::NOP, BelowState::B1},
        {Action::RD, BelowState::B2},
        {Action::NOP, BelowState::B1},
    }},
    {{
        {Action::NOP, BelowState::B2},
        {Action::SD, BelowState::B2},
        {Action::NOP, BelowState::B2},
    }},
}};

/// Port of `do_pua_shaping`.
bool do_pua_shaping(const ShaperFont& font, Buffer& buffer) {
    AboveState above_state = ABOVE_START_STATE[size_t(Consonant::NotConsonant)];
    BelowState below_state = BELOW_START_STATE[size_t(Consonant::NotConsonant)];
    size_t base = 0;

    for (size_t i = 0; i < buffer.len(); ++i) {
        if (i >= buffer.glyph_infos().size()) return false;
        const uint32_t glyph = buffer.glyph_infos()[i].glyph_id;
        const Mark mt = get_mark_type(glyph);

        if (mt == Mark::NotMark) {
            const Consonant ct = get_consonant_type(glyph);
            above_state = ABOVE_START_STATE[size_t(ct)];
            below_state = BELOW_START_STATE[size_t(ct)];
            base = i;
            continue;
        }

        const AboveStateMachineEdge& above_edge =
            ABOVE_STATE_MACHINE[size_t(above_state)][size_t(mt)];
        const BelowStateMachineEdge& below_edge =
            BELOW_STATE_MACHINE[size_t(below_state)][size_t(mt)];
        above_state = above_edge.next_state;
        below_state = below_edge.next_state;

        // At least one of the above/below actions is NOP.
        const Action action =
            above_edge.action != Action::NOP ? above_edge.action : below_edge.action;

        buffer.unsafe_to_break(base, i);
        const size_t target = action == Action::RD ? base : i;
        if (target >= buffer.glyph_infos().size()) return false;
        GlyphInfo& info = buffer.glyph_infos_mut()[target];
        info.glyph_id = pua_shape(info.glyph_id, action, font);
    }
    return true;
}

/// Port of `move_nikhahit`.
std::optional<size_t> move_nikhahit(Buffer& buffer, size_t end) {
    const auto is_above_base_mark = [](uint32_t u) {
        u = u & ~uint32_t(0x0080);
        return (u >= 0x0E34 && u <= 0x0E37) || (u >= 0x0E47 && u <= 0x0E4E) ||
               u == 0x0E31 || u == 0x0E3B;
    };

    if (end < 2) return std::nullopt;
    const size_t nikhahit = end - 2;
    // Make Nikhahit be recognized as a ccc=0 mark when zeroing widths.
    if (nikhahit >= buffer.out_info_mut().size()) return std::nullopt;
    buffer.out_info_mut()[nikhahit].set_general_category(
        unicode::GeneralCategory::NON_SPACING_MARK);

    size_t start = nikhahit;
    while (start > 0) {
        const auto& out = buffer.out_info();
        if (start - 1 >= out.size()) return std::nullopt;
        if (!is_above_base_mark(out[start - 1].glyph_id)) break;
        --start;
    }
    if (start < nikhahit) {
        buffer.merge_out_clusters(start, end);
        auto& out = buffer.out_info_mut();
        if (nikhahit < out.size() && start <= nikhahit) {
            // `rotate_right(1)` over `out[start..=nikhahit]`.
            const GlyphInfo last = out[nikhahit];
            for (size_t i = nikhahit; i > start; --i) out[i] = out[i - 1];
            out[start] = last;
        }
    }
    return start;
}

} // namespace

/// Port of `preprocess_text`.
///
/// Rust tests `plan.script == Some(THAI) && !plan.ot_map.found_script(Gsub)` to
/// decide whether the PUA fallback runs; the port takes that as a flag, because
/// the plan is not ported yet. `shape()` will pass the same two conditions.
std::optional<bool> thai_preprocess_text(Buffer& buffer, const ShaperFont& font,
                                         bool apply_pua_shaping) {
    const auto is_sara_am = [](uint32_t u) { return (u & ~uint32_t(0x0080)) == 0x0E33; };
    const auto nikhahit_from_sara_am = [](uint32_t u) { return u - 0x0E33 + 0x0E4D; };
    const auto sara_aa_from_sara_am = [](uint32_t u) { return u - 1; };

    buffer.clear_output();
    buffer.set_idx(0);
    while (buffer.idx() < buffer.len()) {
        const GlyphInfo* cur = buffer.cur(0);
        if (!cur) return std::nullopt;
        const uint32_t u = cur->glyph_id;
        if (!is_sara_am(u)) {
            buffer.next_glyph();
            continue;
        }

        // Is SARA AM. Decompose and reorder.
        buffer.output_glyph(nikhahit_from_sara_am(u));
        if (buffer.out_len() >= 1 && buffer.out_len() - 1 < buffer.out_info().size()) {
            buffer.out_info_mut()[buffer.out_len() - 1].set_continuation();
        }
        buffer.replace_glyph(sara_aa_from_sara_am(u));

        const size_t end = buffer.out_len();
        const size_t start = move_nikhahit(buffer, end).value_or(end >= 2 ? end - 2 : 0);

        // Since we decomposed, and NIKHAHIT is combining, merge clusters with
        // the previous cluster.
        if (start != 0) buffer.merge_out_grapheme_clusters(start - 1, end);
    }

    buffer.sync();

    // If the font has Thai GSUB, we are done.
    if (apply_pua_shaping) {
        if (!do_pua_shaping(font, buffer)) buffer.index_failed();
    }
    return true;
}

/// Port of `thai.rs`'s `preprocess_text` hook. The private-use fallback only
/// runs when the script is Thai and the font has no Thai GSUB.
bool preprocess_text_thai(const harfrust::ShapePlan& plan, const ShaperFont& font,
                          Buffer& buffer) {
    const bool apply_pua_shaping = plan.script.has_value() && *plan.script == Script::THAI &&
                                   !plan.ot_map.found_script(LayoutTableKind::Gsub);
    return thai_preprocess_text(buffer, font, apply_pua_shaping).has_value();
}

/// Port of `THAI_SHAPER`.
const OtShaper THAI_SHAPER{
    .preprocess_text = preprocess_text_thai,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::Auto,
    .setup_masks = nullptr,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::ByGdefLate,
    .fallback_position = false,
};

} // namespace harfrust::ot
