// Port of read-fonts-0.47.0/src/tables/gdef.rs + generated/generated_gdef.rs.
//
// GDEF is where a font declares each glyph's class, mark attachment class and
// mark glyph sets. The shaper needs all three: `check_glyph_property` filters
// lookups by class, and mark filtering sets gate mark lookups.
//
// Only the members shaping reads are ported. The attach list and ligature caret
// list are not read by harfrust at all, and the item variation store is only
// needed for variable fonts, so they are left out with a note.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::gdef {

/// Port of `GlyphClass` constants: the GDEF class numbers.
namespace glyph_class {
inline constexpr uint16_t UNCLASSIFIED = 0;
inline constexpr uint16_t BASE = 1;
inline constexpr uint16_t LIGATURE = 2;
inline constexpr uint16_t MARK = 3;
inline constexpr uint16_t COMPONENT = 4;
} // namespace glyph_class

/// Port of `Gdef::MIN_SIZE`: version (4) + four Offset16 fields.
inline constexpr size_t GDEF_MIN_SIZE = 12;

/// Port of `Gdef` (version 1.0 and 1.2 headers).
///
/// The offsets are kept rather than resolved, because the tables they point at
/// are parsed on demand and only when the shaper asks. A missing table is a
/// zero offset, which Rust spells `Nullable<Offset16>`.
class Gdef {
public:
    /// Port of `Gdef::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("GDEF");

    /// Port of `Gdef::read`: validates the header size.
    static std::optional<Gdef> read(const FontData& data) {
        if (data.len() < GDEF_MIN_SIZE) return std::nullopt;
        Gdef gdef;
        gdef.data_ = data;
        return gdef;
    }

    /// Port of `version`: major/minor packed as a `u32`.
    [[nodiscard]] uint32_t version() const { return *data_.read_u32(0); }
    [[nodiscard]] uint16_t major() const { return static_cast<uint16_t>(version() >> 16); }
    [[nodiscard]] uint16_t minor() const { return static_cast<uint16_t>(version() & 0xFFFF); }

    /// Port of `glyph_class_def_offset`: 0 when absent.
    [[nodiscard]] uint16_t glyph_class_def_offset() const { return *data_.read_u16(4); }
    /// Port of `attach_list_offset` (not read by the shaper, kept for parity).
    [[nodiscard]] uint16_t attach_list_offset() const { return *data_.read_u16(6); }
    /// Port of `lig_caret_list_offset` (not read by the shaper).
    [[nodiscard]] uint16_t lig_caret_list_offset() const { return *data_.read_u16(8); }
    /// Port of `mark_attach_class_def_offset`: 0 when absent.
    [[nodiscard]] uint16_t mark_attach_class_def_offset() const { return *data_.read_u16(10); }

    /// Port of `mark_glyph_sets_def_offset`, present from version 1.2 on.
    ///
    /// A 1.0 table has no such field, so it reads as absent rather than as the
    /// first four bytes of the next table.
    [[nodiscard]] std::optional<uint16_t> mark_glyph_sets_def_offset() const {
        if (major() < 1 || (major() == 1 && minor() < 2)) return std::nullopt;
        const auto value = data_.read_u16(12);
        if (!value.has_value()) return std::nullopt;
        return *value;
    }

    /// The bytes of a subtable starting `offset` bytes into GDEF.
    [[nodiscard]] std::optional<FontData> at(uint16_t offset) const {
        if (offset == 0 || offset >= data_.len()) return std::nullopt;
        // `FontData::slice` takes [start, end), unlike Rust's `get(offset..)`.
        return data_.slice(offset, data_.len());
    }

    [[nodiscard]] const FontData& data() const { return data_; }

private:
    FontData data_;
};

/// Port of `MarkGlyphSets` (`GdefMarkGlyphSets` in some read-fonts versions):
/// a list of Coverage offsets, one per mark glyph set.
class MarkGlyphSets {
public:
    /// Port of `MarkGlyphSets::read`: format (2) + count (2) + offsets.
    static std::optional<MarkGlyphSets> read(const FontData& data) {
        if (data.len() < 4) return std::nullopt;
        MarkGlyphSets sets;
        sets.data_ = data;
        return sets;
    }

    /// Port of `format`: must be 1.
    [[nodiscard]] uint16_t format() const { return *data_.read_u16(0); }
    /// Port of `mark_glyph_set_count`.
    [[nodiscard]] uint16_t mark_glyph_set_count() const { return *data_.read_u16(2); }

    /// Port of `mark_glyph_set_offsets`: the Coverage offset at `index`.
    ///
    /// The offsets are `Offset32`, not `Offset16`: `MarkGlyphSetsFormat1` is
    /// `format(2) count(2) coverageOffsets[count](Offset32)`. Reading them as
    /// 16-bit took the high half of each offset (0, 20, 0, 216 instead of 20,
    /// 216, 250, 440), so every mark glyph set pointed at the wrong bytes and
    /// `is_mark_glyph` answered "no" for glyphs the set contains.
    [[nodiscard]] std::optional<uint32_t> mark_glyph_set_offset(size_t index) const {
        if (index >= mark_glyph_set_count()) return std::nullopt;
        const size_t at = 4 + index * 4;
        if (at > data_.len() || data_.len() - at < 4) return std::nullopt;
        return data_.read_u32(at);
    }

    [[nodiscard]] const FontData& data() const { return data_; }

private:
    FontData data_;
};

} // namespace read_fonts::tables::gdef
