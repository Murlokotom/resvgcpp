// Port of harfrust-0.16.1/src/ot/mod.rs (the parts that need no buffer).
//
// `LayoutTableKind` selects GSUB or GPOS, and the helpers here answer the three
// questions the shaper asks of a layout table: which script, which language
// system, and where a feature tag lives.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "ot/layout.hpp"
#include "types.hpp"

namespace harfrust::ot {

/// Port of `LayoutTableKind`: the two OpenType layout tables, in a fixed order.
enum class LayoutTableKind : uint8_t { Gsub = 0, Gpos = 1 };

/// Port of `LayoutTableKind::iter()`.
inline constexpr std::array<LayoutTableKind, 2> LAYOUT_TABLE_KINDS = {
    LayoutTableKind::Gsub, LayoutTableKind::Gpos};

/// Port of `Index<LayoutTableKind>` for arrays: `tables[table_index]`.
constexpr size_t index_of(LayoutTableKind kind) { return static_cast<size_t>(kind); }

/// A script the font offers and the index the shaper picked for it.
struct SelectedScript {
    /// True when the match came from the `DFLT`/fallback entry rather than a
    /// script tag the caller asked for.
    bool is_fallback = false;
    uint16_t index = 0;
    read_fonts::types::Tag tag;
};

/// Port of `LayoutTable::feature_index`: the first FeatureRecord with `tag`.
[[nodiscard]] std::optional<uint16_t> feature_index(const LayoutTable& table,
                                                     read_fonts::types::Tag tag);

/// Port of `LayoutTable::script_list().select(script_tags)`.
///
/// Rust's `ScriptList::select` walks the caller's tags in order and falls back
/// to `DFLT`, then to the last entry, reporting which case matched. The port
/// keeps the same order so a font with both `latn` and `DFLT` resolves the same
/// way.
[[nodiscard]] std::optional<SelectedScript> select_script(
    const LayoutTable& table, const std::vector<read_fonts::types::Tag>& script_tags);

/// Port of `LayoutTable::select_script_language`: the LangSys index for the
/// first matching tag, else the `dflt` entry, else nothing.
[[nodiscard]] std::optional<uint16_t> select_script_language(
    const LayoutTable& table, uint16_t script_index,
    const std::vector<read_fonts::types::Tag>& lang_tags);

/// Port of `LayoutTable::get_required_language_feature`: the required feature
/// index of a LangSys, and its tag.
struct RequiredFeature {
    uint16_t index = 0;
    read_fonts::types::Tag tag;
};

[[nodiscard]] std::optional<RequiredFeature> get_required_language_feature(
    const LayoutTable& table, uint16_t script_index, uint16_t lang_index);

/// One entry of `LanguageFeatures`: the index of a feature and its tag.
struct LanguageFeature {
    uint16_t index = 0;
    read_fonts::types::Tag tag;
};

/// Port of `LayoutTable::find_language_feature`: the index of the first feature
/// in the chosen LangSys with `tag`.
///
/// Rust searches the LangSys's feature list and compares tags; the port walks
/// the same list in the same order, so the first match is the same one.
[[nodiscard]] std::optional<uint16_t> language_feature_index(
    const LayoutTable& table, uint16_t script_index, std::optional<uint16_t> lang_index,
    read_fonts::types::Tag tag);

/// Port of `LayoutTable::feature_index` for the `F_GLOBAL_SEARCH` path, which
/// is the same function; the alias names the call site.
[[nodiscard]] inline std::optional<uint16_t> feature_index_global(
    const LayoutTable& table, read_fonts::types::Tag tag) {
    return feature_index(table, tag);
}

/// Port of `LayoutTable::language_features`: the features listed by the chosen
/// LangSys, in the order the table lists them.
[[nodiscard]] std::vector<LanguageFeature> language_features(const LayoutTable& table,
                                                             uint16_t script_index,
                                                             std::optional<uint16_t> lang_index);

} // namespace harfrust::ot
