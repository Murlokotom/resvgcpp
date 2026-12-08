// Port of harfrust-0.16.1/src/ot/shaper/indic.rs, part 1: the vocabulary.
//
// The Indic shaper has four independent machines' worth of state layered on one
// syllable model: a category per glyph (what it *is*: consonant, vowel sign,
// halant), a position per glyph (where it goes relative to the base), a
// syllable type from the ragel machine, and per-script configuration. This file
// holds the first, second and fourth; the syllable machine is
// `indic_machine.cpp`, and the reordering is `indic.cpp`.
//
// The category and position values are not arbitrary: the ragel machine's
// transition tables are keyed on them, and the `packtab` category table packs
// them into one 16-bit entry. They are copied from `category::*` and
// `position::*` exactly.

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "script.hpp"
#include "tag.hpp"

namespace harfrust {
struct GlyphInfo;
} // namespace harfrust

namespace harfrust::ot {

/// Port of `Category` (`type Category = u8`).
using IndicCategory = uint8_t;

/// Port of `category::*`.
///
/// C++ deviation: upstream this is `mod category`, which cannot coexist with a
/// function or variable named `category`; the port spells it `indic_category`.
namespace indic_category {
inline constexpr uint8_t OT_X = 0;
inline constexpr uint8_t OT_C = 1;
inline constexpr uint8_t OT_V = 2;
inline constexpr uint8_t OT_N = 3;
inline constexpr uint8_t OT_H = 4;
inline constexpr uint8_t OT_ZWNJ = 5;
inline constexpr uint8_t OT_ZWJ = 6;
inline constexpr uint8_t OT_M = 7;
inline constexpr uint8_t OT_SM = 8;
inline constexpr uint8_t OT_A = 9;
inline constexpr uint8_t OT_VD = OT_A;
inline constexpr uint8_t OT_PLACEHOLDER = 10;
inline constexpr uint8_t OT_GB = OT_PLACEHOLDER;
inline constexpr uint8_t OT_DOTTEDCIRCLE = 11;
inline constexpr uint8_t OT_RS = 12;
inline constexpr uint8_t OT_MPst = 13;
inline constexpr uint8_t OT_Repha = 14;
inline constexpr uint8_t OT_Ra = 15;
inline constexpr uint8_t OT_CM = 16;
inline constexpr uint8_t OT_Symbol = 17;
inline constexpr uint8_t OT_CS = 18;

// Khmer and Myanmar shapers.
inline constexpr uint8_t OT_VAbv = 20;
inline constexpr uint8_t OT_VBlw = 21;
inline constexpr uint8_t OT_VPre = 22;
inline constexpr uint8_t OT_VPst = 23;

// Khmer.
inline constexpr uint8_t OT_Robatic = 25;
inline constexpr uint8_t OT_Xgroup = 26;
inline constexpr uint8_t OT_Ygroup = 27;

// Myanmar.
inline constexpr uint8_t OT_As = 32;
inline constexpr uint8_t OT_MH = 35;
inline constexpr uint8_t OT_MR = 36;
inline constexpr uint8_t OT_MW = 37;
inline constexpr uint8_t OT_MY = 38;
inline constexpr uint8_t OT_PT = 39;
inline constexpr uint8_t OT_VS = 40;
inline constexpr uint8_t OT_ML = 41;

inline constexpr uint8_t OT_SMPst = 57;

/// Port of `category::IV`, defined there because the ragel file cannot export
/// it and the Myanmar machine shares the value.
inline constexpr uint8_t IV = 2;
} // namespace indic_category

/// Port of `position::*`.
namespace indic_position {
inline constexpr uint8_t POS_START = 0;

inline constexpr uint8_t POS_RA_TO_BECOME_REPH = 1;
inline constexpr uint8_t POS_PRE_M = 2;
inline constexpr uint8_t POS_PRE_C = 3;

inline constexpr uint8_t POS_BASE_C = 4;
inline constexpr uint8_t POS_AFTER_MAIN = 5;

inline constexpr uint8_t POS_ABOVE_C = 6;

inline constexpr uint8_t POS_BEFORE_SUB = 7;
inline constexpr uint8_t POS_BELOW_C = 8;
inline constexpr uint8_t POS_AFTER_SUB = 9;

inline constexpr uint8_t POS_BEFORE_POST = 10;
inline constexpr uint8_t POS_POST_C = 11;
inline constexpr uint8_t POS_AFTER_POST = 12;

inline constexpr uint8_t POS_SMVD = 13;

inline constexpr uint8_t POS_END = 14;
} // namespace indic_position

/// Port of `SyllableType` (defined in the ragel file, used by the shaper).
enum class SyllableType : uint8_t {
    ConsonantSyllable = 0,
    VowelSyllable,
    StandaloneCluster,
    SymbolCluster,
    BrokenCluster,
    NonIndicCluster,
};

/// Port of `RephPosition`.
enum class RephPosition : uint8_t { AfterMain, BeforeSub, BeforePost, AfterSub, AfterPost };

/// Port of `RephMode`.
enum class RephMode : uint8_t { Implicit, Explicit, LogRepha };

/// Port of `BlwfMode`.
enum class BlwfMode : uint8_t { PreAndPost, PostOnly };

/// Port of `IndicConfig`.
struct IndicConfig {
    /// `None` for the config that is only a sentinel.
    std::optional<Script> script;
    bool has_old_spec = false;
    /// The script's halant/virama codepoint, which decides a few reph rules.
    uint32_t virama = 0;
    RephPosition reph_pos = RephPosition::AfterMain;
    RephMode reph_mode = RephMode::Implicit;
    BlwfMode blwf_mode = BlwfMode::PreAndPost;
};

/// Port of `INDIC_CONFIGS`. The crate's array has one sentinel (no script) then
/// the nine Indic scripts in this order; Khmer and Myanmar have their own
/// arrays in their own shapers.
inline constexpr std::array<IndicConfig, 11> INDIC_CONFIGS = {{
    {std::nullopt, false, 0, RephPosition::AfterMain, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::DEVANAGARI, true, 0x094D, RephPosition::BeforePost, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::BENGALI, true, 0x09CD, RephPosition::AfterSub, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::GURMUKHI, true, 0x0A4D, RephPosition::BeforeSub, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::GUJARATI, true, 0x0ACD, RephPosition::BeforePost, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::ORIYA, true, 0x0B4D, RephPosition::AfterMain, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::TAMIL, true, 0x0BCD, RephPosition::AfterPost, RephMode::Implicit,
     BlwfMode::PreAndPost},
    {Script::TELUGU, true, 0x0C4D, RephPosition::AfterPost, RephMode::Explicit,
     BlwfMode::PostOnly},
    {Script::KANNADA, true, 0x0CCD, RephPosition::AfterPost, RephMode::Implicit,
     BlwfMode::PostOnly},
    {Script::MALAYALAM, true, 0x0D4D, RephPosition::AfterMain, RephMode::LogRepha,
     BlwfMode::PreAndPost},
    {Script::SINHALA, false, 0x0DCA, RephPosition::AfterPost, RephMode::Explicit,
     BlwfMode::PreAndPost},
}};

/// Port of `INDIC_FEATURES`: the feature tags in the order the shaper applies
/// them, paired with their map flags.
struct IndicFeature {
    const char* tag;
    uint32_t flags;
};

/// The `Tag` for an `IndicFeature::tag`, which is a NUL-terminated four-char
/// string rather than the array reference `Tag::from_bytes` takes.
[[nodiscard]] inline Tag indic_feature_tag(const char* bytes) {
    return Tag((uint32_t(uint8_t(bytes[0])) << 24) | (uint32_t(uint8_t(bytes[1])) << 16) |
               (uint32_t(uint8_t(bytes[2])) << 8) | uint32_t(uint8_t(bytes[3])));
}

inline constexpr std::array<IndicFeature, 17> INDIC_FEATURES = {{
    // Applied one at a time after initial reordering, constrained to the
    // syllable.
    {"nukt", 0},  // flags filled from feature_flags below; see indic.cpp
    {"akhn", 0},
    {"rphf", 0},
    {"rkrf", 0},
    {"pref", 0},
    {"blwf", 0},
    {"abvf", 0},
    {"half", 0},
    {"pstf", 0},
    {"vatu", 0},
    {"cjct", 0},
    // Applied all at once after final reordering, constrained to the syllable.
    {"init", 0},
    {"pres", 0},
    {"abvs", 0},
    {"blws", 0},
    {"psts", 0},
    {"haln", 0},
}};

/// Port of `indic_feature::*`, the INDIC_FEATURES indices. Must be kept in
/// step with the array above.
namespace indic_feature {
inline constexpr size_t NUKT = 0;
inline constexpr size_t AKHN = 1;
inline constexpr size_t RPHF = 2;
inline constexpr size_t RKRF = 3;
inline constexpr size_t PREF = 4;
inline constexpr size_t BLWF = 5;
inline constexpr size_t ABVF = 6;
inline constexpr size_t HALF = 7;
inline constexpr size_t PSTF = 8;
inline constexpr size_t VATU = 9;
inline constexpr size_t CJCT = 10;
inline constexpr size_t INIT = 11;
inline constexpr size_t PRES = 12;
inline constexpr size_t ABVS = 13;
inline constexpr size_t BLWS = 14;
inline constexpr size_t PSTS = 15;
inline constexpr size_t HALN = 16;
} // namespace indic_feature

/// Port of `set_indic_properties`: fill a glyph's category and position from
/// the generated table. Declared here, defined in `indic.cpp`, because it needs
/// the buffer's glyph type.
///
/// C++ deviation: `GlyphInfo` lives in `harfrust`, not `harfrust::ot`, so the
/// declaration names it fully rather than forward-declaring a second type.
void set_indic_properties(harfrust::GlyphInfo& info);

} // namespace harfrust::ot
