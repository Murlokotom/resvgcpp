// Port of read-fonts-0.47.0/src/tables/cmap.rs (+
// generated/generated_cmap.rs), the subset `skrifa`'s `Charmap` drives.
//
// Every subtable is a borrowed slice parsed lazily, exactly like the generated
// code: `read` checks only `MIN_SIZE`, and each array accessor reports an
// out-of-bounds or non-multiple length as an empty array (`unwrap_or_default`),
// which is what makes a truncated subtable map nothing instead of panicking.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::cmap {

/// Port of `MapVariant`.
struct MapVariant {
    enum class Kind { UseDefault, Variant } kind = Kind::UseDefault;
    types::GlyphId glyph;

    static MapVariant use_default() { return MapVariant{Kind::UseDefault, {}}; }
    static MapVariant variant(types::GlyphId glyph) { return MapVariant{Kind::Variant, glyph}; }
};

/// Port of `PlatformId`.
struct PlatformId {
    enum class Kind { Unicode, Macintosh, ISO, Windows, Custom, Unknown } kind = Kind::Unicode;

    /// Port of `PlatformId::new`: unknown values map to `Unknown`.
    static constexpr PlatformId new_(uint16_t raw) {
        switch (raw) {
            case 0: return PlatformId{Kind::Unicode};
            case 1: return PlatformId{Kind::Macintosh};
            case 2: return PlatformId{Kind::ISO};
            case 3: return PlatformId{Kind::Windows};
            case 4: return PlatformId{Kind::Custom};
            default: return PlatformId{Kind::Unknown};
        }
    }

    bool operator==(const PlatformId& o) const = default;
};

/// Port of the encoding constants at the top of `cmap.rs`.
inline constexpr uint16_t WINDOWS_SYMBOL_ENCODING = 0;
inline constexpr uint16_t WINDOWS_UNICODE_BMP_ENCODING = 1;
inline constexpr uint16_t WINDOWS_UNICODE_FULL_ENCODING = 10;
inline constexpr uint16_t UNICODE_1_0_ENCODING = 0;
inline constexpr uint16_t UNICODE_1_1_ENCODING = 1;
inline constexpr uint16_t UNICODE_ISO_ENCODING = 2;
inline constexpr uint16_t UNICODE_2_0_BMP_ENCODING = 3;
inline constexpr uint16_t UNICODE_2_0_FULL_ENCODING = 4;
inline constexpr uint16_t UNICODE_VARIATION_SEQUENCES_ENCODING = 5;
inline constexpr uint16_t UNICODE_FULL_ENCODING = 6;

/// Port of `VariationSelector` / `VariationSelector15` (both are 11 bytes: a
/// 24-bit selector and two nullable offsets).
struct VariationSelectorRecord {
    uint32_t var_selector = 0;
    uint32_t default_uvs_offset = 0;
    uint32_t non_default_uvs_offset = 0;

    /// Port of `VariationSelector::RAW_BYTE_LEN`.
    static constexpr size_t RAW_BYTE_LEN = 11;
};

/// Port of `UnicodeRange`.
struct UnicodeRange {
    uint32_t start_unicode_value = 0;
    uint8_t additional_count = 0;

    /// Port of `UnicodeRange::RAW_BYTE_LEN`.
    static constexpr size_t RAW_BYTE_LEN = 4;
};

/// Port of `EncodingRecord`.
struct EncodingRecord {
    PlatformId platform_id;
    uint16_t encoding_id = 0;
    uint32_t subtable_offset = 0;

    /// Port of `EncodingRecord::RAW_BYTE_LEN`.
    static constexpr size_t RAW_BYTE_LEN = 8;

    /// Port of `EncodingRecord::is_symbol`.
    bool is_symbol() const {
        return platform_id == PlatformId{PlatformId::Kind::Windows} &&
               encoding_id == WINDOWS_SYMBOL_ENCODING;
    }
    /// Port of `EncodingRecord::is_mac_roman`.
    bool is_mac_roman() const {
        return platform_id == PlatformId{PlatformId::Kind::Macintosh} && encoding_id == 0;
    }
};

/// Port of `CmapIterLimits`.
struct CmapIterLimits {
    uint32_t max_char = 0x10FFFF;
    uint32_t glyph_count = 0xFFFF;
};

/// Port of `UvsSubtable`: format 14 or 15, over the subtable's own data.
class UvsSubtable {
public:
    UvsSubtable() = default;

    /// Port of `From<Cmap14>` / `From<Cmap15>`.
    static UvsSubtable from(const FontData& data, std::vector<VariationSelectorRecord> selectors,
                            uint16_t format) {
        UvsSubtable table;
        table.data_ = data;
        table.selectors_ = std::move(selectors);
        table.format_ = format;
        return table;
    }

    /// Port of `format()`.
    uint16_t format() const { return format_; }
    /// Port of `var_selector()`.
    const std::vector<VariationSelectorRecord>& var_selector() const { return selectors_; }

    /// Port of `UvsSubtable::map_variant`.
    std::optional<MapVariant> map_variant(uint32_t codepoint, uint32_t selector) const;

    /// Port of `UvsSubtable::iter_with_limits` as a materialized sequence.
    std::vector<std::tuple<uint32_t, uint32_t, MapVariant>> iter_with_limits(
        const CmapIterLimits& limits) const;

private:
    /// Port of `UvsSubtable::non_default_uvs`.
    std::optional<std::vector<std::pair<uint32_t, types::GlyphId>>> non_default_uvs(
        const VariationSelectorRecord& record) const;

    FontData data_;
    std::vector<VariationSelectorRecord> selectors_;
    uint16_t format_ = 14;
};

/// Port of `CmapSubtable`: one parsed subtable, kept as its format plus the
/// slice it was read from.
class CmapSubtable {
public:
    CmapSubtable() = default;

    /// Port of `CmapSubtable::read_with_args`: format at offset 0, then the
    /// matching `MIN_SIZE` check.
    static std::optional<CmapSubtable> read(const FontData& data);

    /// Port of `format()`.
    uint16_t format() const { return format_; }
    /// Port of `offset_data()`.
    const FontData& offset_data() const { return data_; }

    /// Port of `CmapSubtable::map_codepoint` (formats 0/4/6/10/12/13).
    std::optional<types::GlyphId> map_codepoint(uint32_t codepoint) const;

    /// Port of `CmapSubtable::language` (0 for formats without one).
    uint32_t language() const;

    /// Port of `CmapSubtable::iter_with_limits`, restricted to the formats
    /// `skrifa` reads through it (4/12/13). Other formats yield nothing.
    std::vector<std::pair<uint32_t, types::GlyphId>> iter_with_limits(
        const CmapIterLimits& limits) const;

    /// Port of `Cmap14::var_selector` / `Cmap15::var_selector`: the selector
    /// records, decoded once (Rust keeps a lazily read array).
    std::vector<VariationSelectorRecord> variation_selectors() const;

private:
    uint16_t format_ = 0;
    FontData data_;
};

/// Port of each generated `MIN_SIZE`, keyed by format. `nullopt` = unknown
/// format, which `CmapSubtable::read` treats as a parse failure.
std::optional<size_t> min_size_for_format(uint16_t format);

/// Port of `Cmap` (the `cmap` table).
class Cmap {
public:
    /// Port of `Cmap::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("cmap");
    /// Port of `Cmap::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 4;

    /// Port of `Cmap::read`.
    static std::optional<Cmap> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Cmap cmap;
        cmap.data_ = data;
        return cmap;
    }

    /// Port of `version()`.
    uint16_t version() const { return *data_.read_u16(0); }
    /// Port of `num_tables()`.
    uint16_t num_tables() const { return *data_.read_u16(2); }

    /// Port of `encoding_records()`. `num_tables` records at offset 4.
    const std::vector<EncodingRecord>& encoding_records() const;
    /// Port of `offset_data()`.
    const FontData& offset_data() const { return data_; }

    /// Port of `Cmap::subtable`.
    std::optional<CmapSubtable> subtable(uint16_t index) const;

    /// Port of `Cmap::map_codepoint`: the first record whose subtable maps.
    std::optional<types::GlyphId> map_codepoint(uint32_t codepoint) const;

    /// Port of `Cmap::best_subtable`.
    std::optional<std::tuple<uint16_t, EncodingRecord, CmapSubtable>> best_subtable() const;

    /// Port of `Cmap::uvs_subtable`.
    std::optional<std::tuple<uint16_t, UvsSubtable>> uvs_subtable() const;

private:
    FontData data_;
    mutable std::vector<EncodingRecord> records_;
    mutable bool records_read_ = false;
};

/// Port of `Dmap`: a `cmap`-shaped table read from the `DMAP` tag.
class Dmap {
public:
    /// Port of `Dmap::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("DMAP");
    static constexpr size_t MIN_SIZE = Cmap::MIN_SIZE;

    static std::optional<Dmap> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Dmap dmap;
        dmap.data_ = data;
        return dmap;
    }

    /// Port of `Dmap::as_cmap`.
    Cmap as_cmap() const { return *Cmap::read(data_); }
    /// Port of `offset_data()`.
    const FontData& offset_data() const { return data_; }

private:
    FontData data_;
};

} // namespace read_fonts::tables::cmap
