// Port of skrifa-0.50.0/src/charmap.rs

#include "charmap.hpp"

#include <algorithm>

#include "font.hpp"
#include "table_provider.hpp"

namespace skrifa::charmap {

namespace {

using read_fonts::tables::cmap::Cmap;
using read_fonts::tables::cmap::CmapSubtable;
using read_fonts::tables::cmap::EncodingRecord;
using read_fonts::tables::cmap::PlatformId;

constexpr GlyphId NOTDEF = GlyphId::new_glyph(0);

// Encoding ids named by `MappingSelection::new`.
constexpr uint16_t ENCODING_MS_SYMBOL = 0;
constexpr uint16_t ENCODING_MS_UNICODE_CS = 1;
constexpr uint16_t ENCODING_APPLE_ID_UNICODE_32 = 4;
constexpr uint16_t ENCODING_APPLE_ID_VARIANT_SELECTOR = 5;
constexpr uint16_t ENCODING_UNICODE_FULL_REPERTOIRE = 6;
constexpr uint16_t ENCODING_MS_ID_UCS_4 = 10;

/// Port of `MappingKind`: the ordering is the priority (greater is better).
enum class MappingKind { None = 0, UnicodeBmp = 1, UnicodeFull = 2, Symbol = 3 };

/// Case analysis shared by the two selection passes: which `MappingKind` an
/// encoding record is a candidate for (`nullopt` = not a codepoint map).
std::optional<MappingKind> candidate_kind(PlatformId::Kind platform, uint16_t encoding_id) {
    // Unicode variation sequences are chosen by `uvs_subtable`, not here.
    if (platform == PlatformId::Kind::Unicode && encoding_id == ENCODING_APPLE_ID_VARIANT_SELECTOR) {
        return std::nullopt;
    }
    if (platform == PlatformId::Kind::Windows && encoding_id == ENCODING_MS_SYMBOL) {
        return MappingKind::Symbol;
    }
    if ((platform == PlatformId::Kind::Windows && encoding_id == ENCODING_MS_ID_UCS_4) ||
        (platform == PlatformId::Kind::Unicode && encoding_id == ENCODING_APPLE_ID_UNICODE_32) ||
        (platform == PlatformId::Kind::Unicode && encoding_id == ENCODING_UNICODE_FULL_REPERTOIRE)) {
        return MappingKind::UnicodeFull;
    }
    if (platform == PlatformId::Kind::ISO || platform == PlatformId::Kind::Unicode ||
        (platform == PlatformId::Kind::Windows && encoding_id == ENCODING_MS_UNICODE_CS)) {
        return MappingKind::UnicodeBmp;
    }
    return std::nullopt;
}

std::optional<CmapSubtable> record_subtable(const Cmap& cmap, const EncodingRecord& record) {
    const auto data = cmap.offset_data().split_off(record.subtable_offset);
    if (!data) return std::nullopt;
    return CmapSubtable::read(*data);
}

} // namespace

// ---------------------------------------------------------------- SupportedSubtable

std::optional<SupportedSubtable> SupportedSubtable::new_(const CmapSubtable& subtable) {
    switch (subtable.format()) {
        case 4: return SupportedSubtable{Kind::Format4, subtable};
        case 12: return SupportedSubtable{Kind::Format12, subtable};
        case 13: return SupportedSubtable{Kind::Format13, subtable};
        default: return std::nullopt;
    }
}

std::optional<SupportedSubtable> SupportedSubtable::from_cmap_record(
    const Cmap& cmap, const EncodingRecord& record) {
    const auto subtable = record_subtable(cmap, record);
    if (!subtable) return std::nullopt;
    return SupportedSubtable::new_(*subtable);
}

// ---------------------------------------------------------------- CodepointSubtable

std::optional<GlyphId> CodepointSubtable::map(uint32_t codepoint) const {
    // Port of `map_impl`: a mapping to glyph 0 counts as unmapped.
    auto map_impl = [&](uint32_t code) -> std::optional<GlyphId> {
        const auto gid = subtable.subtable.map_codepoint(code);
        if (!gid || *gid == NOTDEF) return std::nullopt;
        return gid;
    };
    if (const auto gid = map_impl(codepoint)) return gid;
    if (is_symbol && codepoint <= 0x00FF) {
        // For symbol-encoded OpenType fonts the U+F000..F0FF range is
        // duplicated at U+0000..U+00FF, as Windows does and HarfBuzz mirrors.
        return map_impl(codepoint + 0xF000);
    }
    return std::nullopt;
}

// ---------------------------------------------------------------- selection

TableMappingIndex select_table_mapping_index(const Cmap& cmap) {
    TableMappingIndex index;
    const auto& records = cmap.encoding_records();
    MappingKind kind = MappingKind::None;
    for (size_t i = records.size(); i-- > 0;) {
        const auto& record = records[i];
        const auto candidate =
            candidate_kind(record.platform_id.kind, record.encoding_id);
        if (!candidate) continue;
        if (!SupportedSubtable::from_cmap_record(cmap, record)) continue;
        if (*candidate > kind) {
            kind = *candidate;
            index.codepoint_subtable = uint16_t(i);
            index.codepoint_subtable_is_symbol = *candidate == MappingKind::Symbol;
        }
    }
    if (const auto uvs = cmap.uvs_subtable()) index.variant_subtable = std::get<0>(*uvs);
    return index;
}

TableCharmap select_table_charmap(const Cmap& cmap) {
    TableCharmap out;
    const auto& records = cmap.encoding_records();
    MappingKind kind = MappingKind::None;
    std::optional<SupportedSubtable> chosen;
    bool chosen_is_symbol = false;
    for (size_t i = records.size(); i-- > 0;) {
        const auto& record = records[i];
        const auto candidate = candidate_kind(record.platform_id.kind, record.encoding_id);
        if (!candidate) continue;
        const auto supported = SupportedSubtable::from_cmap_record(cmap, record);
        if (!supported) continue;
        if (*candidate > kind) {
            kind = *candidate;
            chosen = supported;
            chosen_is_symbol = *candidate == MappingKind::Symbol;
        }
    }
    if (chosen) out.codepoint_subtable = CodepointSubtable{*chosen, chosen_is_symbol};
    if (const auto uvs = cmap.uvs_subtable()) out.variant_subtable = std::get<1>(*uvs);
    return out;
}

TableCharmap table_mapping_index_charmap(const TableMappingIndex& index, const Cmap& cmap) {
    TableCharmap out;
    const auto& records = cmap.encoding_records();
    if (index.codepoint_subtable) {
        const uint16_t idx = *index.codepoint_subtable;
        if (idx < records.size()) {
            if (const auto subtable = record_subtable(cmap, records[idx])) {
                if (const auto supported = SupportedSubtable::new_(*subtable)) {
                    out.codepoint_subtable =
                        CodepointSubtable{*supported, index.codepoint_subtable_is_symbol};
                }
            }
        }
    }
    if (index.variant_subtable) {
        const uint16_t idx = *index.variant_subtable;
        if (idx < records.size()) {
            const auto& record = records[idx];
            const auto data = cmap.offset_data().split_off(record.subtable_offset);
            if (data) {
                if (const auto subtable = CmapSubtable::read(*data)) {
                    if (subtable->format() == 14 || subtable->format() == 15) {
                        out.variant_subtable = read_fonts::tables::cmap::UvsSubtable::from(
                            *data, subtable->variation_selectors(), subtable->format());
                    }
                }
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------- Charmap

Charmap Charmap::new_(const read_fonts::FontRef& font) {
    Charmap out;
    if (const auto cmap_table = read_fonts::provider::cmap(font)) {
        out.cmap_ = select_table_charmap(*cmap_table);
    }
    if (const auto dmap_table = read_fonts::provider::dmap(font)) {
        out.dmap_ = select_table_charmap(dmap_table->as_cmap());
    }
    out.cmap_limits_ = read_fonts::provider::cmap_iter_limits_for_font(font);
    return out;
}

bool Charmap::is_symbol() const {
    return (dmap_.codepoint_subtable && dmap_.codepoint_subtable->is_symbol) ||
           (cmap_.codepoint_subtable && cmap_.codepoint_subtable->is_symbol);
}

std::optional<GlyphId> Charmap::map(uint32_t ch) const {
    if (dmap_.codepoint_subtable) {
        if (const auto gid = dmap_.codepoint_subtable->map(ch)) return gid;
    }
    if (!cmap_.codepoint_subtable) return std::nullopt;
    return cmap_.codepoint_subtable->map(ch);
}

std::optional<MapVariant> Charmap::map_variant(uint32_t ch, uint32_t selector) const {
    if (dmap_.variant_subtable) {
        if (const auto found = dmap_.variant_subtable->map_variant(ch, selector)) return found;
    }
    if (!cmap_.variant_subtable) return std::nullopt;
    return cmap_.variant_subtable->map_variant(ch, selector);
}

std::vector<std::pair<uint32_t, GlyphId>> Charmap::mappings() const {
    // Port of `Mappings::next`: merge dmap and cmap; on equal codepoints the
    // dmap entry wins. `SubtableMappings` drops NOTDEF entries.
    auto subtable_mappings = [&](const TableCharmap& table) {
        std::vector<std::pair<uint32_t, GlyphId>> out;
        if (!table.codepoint_subtable) return out;
        for (const auto& item :
             table.codepoint_subtable->subtable.subtable.iter_with_limits(cmap_limits_)) {
            if (item.second != NOTDEF) out.push_back(item);
        }
        return out;
    };
    const auto dmap = subtable_mappings(dmap_);
    const auto cmap = subtable_mappings(cmap_);
    std::vector<std::pair<uint32_t, GlyphId>> out;
    out.reserve(dmap.size() + cmap.size());
    size_t i = 0;
    size_t j = 0;
    while (i < dmap.size() || j < cmap.size()) {
        if (i < dmap.size() && j < cmap.size()) {
            if (dmap[i].first == cmap[j].first) {
                out.push_back(dmap[i]);
                i += 1;
                j += 1;
            } else if (dmap[i].first < cmap[j].first) {
                out.push_back(dmap[i++]);
            } else {
                out.push_back(cmap[j++]);
            }
        } else if (i < dmap.size()) {
            out.push_back(dmap[i++]);
        } else {
            out.push_back(cmap[j++]);
        }
    }
    return out;
}

std::vector<std::tuple<uint32_t, uint32_t, MapVariant>> Charmap::variant_mappings() const {
    std::vector<std::tuple<uint32_t, uint32_t, MapVariant>> out;
    if (dmap_.variant_subtable) {
        const auto items = dmap_.variant_subtable->iter_with_limits(cmap_limits_);
        out.insert(out.end(), items.begin(), items.end());
    }
    if (cmap_.variant_subtable) {
        for (const auto& item : cmap_.variant_subtable->iter_with_limits(cmap_limits_)) {
            const uint32_t ch = std::get<0>(item);
            const uint32_t selector = std::get<1>(item);
            // Skip what the dmap subtable already answers.
            if (dmap_.variant_subtable && dmap_.variant_subtable->map_variant(ch, selector)) {
                continue;
            }
            out.push_back(item);
        }
    }
    return out;
}

// ---------------------------------------------------------------- MappingIndex

MappingIndex MappingIndex::new_(const read_fonts::FontRef& font) {
    MappingIndex index;
    if (const auto cmap_table = read_fonts::provider::cmap(font)) {
        index.cmap = select_table_mapping_index(*cmap_table);
    }
    if (const auto dmap_table = read_fonts::provider::dmap(font)) {
        index.dmap = select_table_mapping_index(dmap_table->as_cmap());
    }
    index.cmap_limits = read_fonts::provider::cmap_iter_limits_for_font(font);
    return index;
}

Charmap MappingIndex::charmap(const read_fonts::FontRef& font) const {
    Charmap out;
    out.cmap_limits_ = cmap_limits;
    if (const auto cmap_table = read_fonts::provider::cmap(font)) {
        out.cmap_ = table_mapping_index_charmap(cmap, *cmap_table);
    }
    if (const auto dmap_table = read_fonts::provider::dmap(font)) {
        out.dmap_ = table_mapping_index_charmap(dmap, dmap_table->as_cmap());
    }
    return out;
}

} // namespace skrifa::charmap
