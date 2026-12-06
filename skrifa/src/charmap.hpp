// Port of skrifa-0.50.0/src/charmap.rs
//
// `usvg` reaches fonts for character lookup only through
// `skrifa::charmap::Charmap::new(&font).map(c)`, but the whole file is ported
// because the selection rules are the subtle part: a symbol subtable wins over
// everything else, then full-repertoire subtables over BMP ones, and the
// encoding records are scanned in reverse, so a later record with the same
// priority does not replace an earlier choice.
//
// Deviation: Rust's `Mappings` / `VariantMappings` are lazy iterator adapters
// over dmap-then-cmap; the port materializes them into vectors with identical
// order and filtering.
#pragma once

#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "tables/cmap.hpp"
#include "types.hpp"

namespace read_fonts {
class FontRef;
} // namespace read_fonts

namespace skrifa::charmap {

/// Port of `skrifa::charmap::MapVariant` (re-exported from `tables::cmap`).
using MapVariant = read_fonts::tables::cmap::MapVariant;
using CmapSubtable = read_fonts::tables::cmap::CmapSubtable;
using CmapIterLimits = read_fonts::tables::cmap::CmapIterLimits;
using GlyphId = read_fonts::types::GlyphId;

/// Port of `SupportedSubtable`: only formats 4, 12 and 13 are used for
/// codepoint lookup.
struct SupportedSubtable {
    enum class Kind { Format4, Format12, Format13 } kind = Kind::Format4;
    CmapSubtable subtable;

    /// Port of `SupportedSubtable::new`.
    static std::optional<SupportedSubtable> new_(const CmapSubtable& subtable);
    /// Port of `SupportedSubtable::from_cmap_record`.
    static std::optional<SupportedSubtable> from_cmap_record(
        const read_fonts::tables::cmap::Cmap& cmap,
        const read_fonts::tables::cmap::EncodingRecord& record);
};

/// Port of `CodepointSubtable`.
struct CodepointSubtable {
    SupportedSubtable subtable;
    /// True if the subtable is a symbol mapping.
    bool is_symbol = false;

    /// Port of `CodepointSubtable::map`.
    std::optional<GlyphId> map(uint32_t codepoint) const;
};

/// Port of `TableCharmap`.
struct TableCharmap {
    std::optional<CodepointSubtable> codepoint_subtable;
    std::optional<read_fonts::tables::cmap::UvsSubtable> variant_subtable;
};

/// Port of `TableMappingIndex`.
struct TableMappingIndex {
    /// Index of the Unicode or symbol mapping subtable.
    std::optional<uint16_t> codepoint_subtable;
    /// True if the above is a symbol mapping.
    bool codepoint_subtable_is_symbol = false;
    /// Index of the Unicode variation selector subtable.
    std::optional<uint16_t> variant_subtable;
};

/// Port of `TableMappingIndex::charmap`.
TableCharmap table_mapping_index_charmap(
    const TableMappingIndex& index, const read_fonts::tables::cmap::Cmap& cmap);

/// Port of the selection `TableCharmap::new` performs.
TableCharmap select_table_charmap(const read_fonts::tables::cmap::Cmap& cmap);

/// Port of the selection `MappingSelection::new` performs, keeping only the
/// indices (`TableMappingIndex`).
TableMappingIndex select_table_mapping_index(const read_fonts::tables::cmap::Cmap& cmap);

/// Port of `Charmap`.
class Charmap {
public:
    Charmap() = default;

    /// Port of `Charmap::new`.
    static Charmap new_(const read_fonts::FontRef& font);

    /// Port of `has_map`.
    bool has_map() const {
        return dmap_.codepoint_subtable.has_value() || cmap_.codepoint_subtable.has_value();
    }
    /// Port of `is_symbol`.
    bool is_symbol() const;
    /// Port of `has_variant_map`.
    bool has_variant_map() const {
        return dmap_.variant_subtable.has_value() || cmap_.variant_subtable.has_value();
    }

    /// Port of `map`.
    std::optional<GlyphId> map(uint32_t ch) const;
    /// Port of `map_variant`.
    std::optional<MapVariant> map_variant(uint32_t ch, uint32_t selector) const;

    /// Port of `mappings`, materialized.
    std::vector<std::pair<uint32_t, GlyphId>> mappings() const;
    /// Port of `variant_mappings`, materialized.
    std::vector<std::tuple<uint32_t, uint32_t, MapVariant>> variant_mappings() const;

public:
    TableCharmap cmap_;
    TableCharmap dmap_;
    CmapIterLimits cmap_limits_;
};

/// Port of `MappingIndex`: cacheable indices of the selected subtables.
struct MappingIndex {
    TableMappingIndex cmap;
    TableMappingIndex dmap;
    CmapIterLimits cmap_limits;

    /// Port of `MappingIndex::new`.
    static MappingIndex new_(const read_fonts::FontRef& font);
    /// Port of `MappingIndex::charmap`.
    Charmap charmap(const read_fonts::FontRef& font) const;
};

} // namespace skrifa::charmap
