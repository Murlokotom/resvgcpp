// Port of read-fonts-0.47.0/src/tables/os2.rs (+\n// generated/generated_os2.rs).
//
// The fields are laid out sequentially; everything from the code-page ranges
// on is gated by the table version. `usvg` reaches the line metrics, the
// vertical placement fields, the strikeout pair, `sx_height`/`s_cap_height`,
// `fs_selection` and `x_avg_char_width`, but every field is mirrored so the
// same offsets and version gates are exercised.
#pragma once

#include <cstdint>
#include <optional>

#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts::tables::os2 {

/// Port of `SelectionFlags` (`fs_selection`).
struct SelectionFlags {
    uint16_t bits = 0;

    static constexpr uint16_t ITALIC = 0x0001;
    static constexpr uint16_t UNDERSCORE = 0x0002;
    static constexpr uint16_t NEGATIVE = 0x0004;
    static constexpr uint16_t OUTLINED = 0x0008;
    static constexpr uint16_t STRIKEOUT = 0x0010;
    static constexpr uint16_t BOLD = 0x0020;
    static constexpr uint16_t REGULAR = 0x0040;
    static constexpr uint16_t USE_TYPO_METRICS = 0x0080;
    static constexpr uint16_t WWS = 0x0100;
    static constexpr uint16_t OBLIQUE = 0x0200;

    bool contains(uint16_t mask) const { return (bits & mask) != 0; }
};

/// Port of `Os2`.
class Os2 {
public:
    /// Port of `Os2::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("OS/2");
    /// Port of `Os2::MIN_SIZE`: the version 0 field set, 78 bytes.
    static constexpr size_t MIN_SIZE = 78;

    static std::optional<Os2> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Os2 os2;
        os2.data_ = data;
        return os2;
    }

    uint16_t version() const { return *data_.read_u16(0); }
    int16_t x_avg_char_width() const { return *data_.read_i16(2); }
    uint16_t us_weight_class() const { return *data_.read_u16(4); }
    uint16_t us_width_class() const { return *data_.read_u16(6); }
    uint16_t fs_type() const { return *data_.read_u16(8); }
    int16_t y_subscript_x_size() const { return *data_.read_i16(10); }
    int16_t y_subscript_y_size() const { return *data_.read_i16(12); }
    int16_t y_subscript_x_offset() const { return *data_.read_i16(14); }
    int16_t y_subscript_y_offset() const { return *data_.read_i16(16); }
    int16_t y_superscript_x_size() const { return *data_.read_i16(18); }
    int16_t y_superscript_y_size() const { return *data_.read_i16(20); }
    int16_t y_superscript_x_offset() const { return *data_.read_i16(22); }
    int16_t y_superscript_y_offset() const { return *data_.read_i16(24); }
    int16_t y_strikeout_size() const { return *data_.read_i16(26); }
    int16_t y_strikeout_position() const { return *data_.read_i16(28); }
    int16_t s_family_class() const { return *data_.read_i16(30); }
    /// The 10 `PANOSE` bytes.
    std::span<const uint8_t> panose_10() const { return data_.bytes().subspan(32, 10); }
    uint32_t ul_unicode_range_1() const { return *data_.read_u32(42); }
    uint32_t ul_unicode_range_2() const { return *data_.read_u32(46); }
    uint32_t ul_unicode_range_3() const { return *data_.read_u32(50); }
    uint32_t ul_unicode_range_4() const { return *data_.read_u32(54); }
    /// Four-character vendor identifier.
    types::Tag ach_vend_id() const { return types::Tag{*data_.read_u32(58)}; }
    SelectionFlags fs_selection() const { return SelectionFlags{*data_.read_u16(62)}; }
    uint16_t us_first_char_index() const { return *data_.read_u16(64); }
    uint16_t us_last_char_index() const { return *data_.read_u16(66); }
    int16_t s_typo_ascender() const { return *data_.read_i16(68); }
    int16_t s_typo_descender() const { return *data_.read_i16(70); }
    int16_t s_typo_line_gap() const { return *data_.read_i16(72); }
    uint16_t us_win_ascent() const { return *data_.read_u16(74); }
    uint16_t us_win_descent() const { return *data_.read_u16(76); }

    /// Version 1 and later.
    std::optional<uint32_t> ul_code_page_range_1() const { return read_versioned_u32(78, 1); }
    /// Version 1 and later.
    std::optional<uint32_t> ul_code_page_range_2() const { return read_versioned_u32(82, 1); }
    /// Version 2 and later.
    std::optional<int16_t> sx_height() const { return read_versioned_i16(86, 2); }
    /// Version 2 and later.
    std::optional<int16_t> s_cap_height() const { return read_versioned_i16(88, 2); }
    /// Version 2 and later.
    std::optional<uint16_t> us_default_char() const { return read_versioned_u16(90, 2); }
    /// Version 2 and later.
    std::optional<uint16_t> us_break_char() const { return read_versioned_u16(92, 2); }
    /// Version 2 and later.
    std::optional<uint16_t> us_max_context() const { return read_versioned_u16(94, 2); }
    /// Version 5 and later.
    std::optional<uint16_t> us_lower_optical_point_size() const {
        return read_versioned_u16(96, 5);
    }
    /// Version 5 and later.
    std::optional<uint16_t> us_upper_optical_point_size() const {
        return read_versioned_u16(98, 5);
    }

private:
    bool at_least(uint16_t minimum) const { return font_types::compatible(version(), minimum); }

    std::optional<uint32_t> read_versioned_u32(size_t offset, uint16_t minimum) const {
        if (!at_least(minimum)) return std::nullopt;
        return data_.read_u32(offset);
    }
    std::optional<uint16_t> read_versioned_u16(size_t offset, uint16_t minimum) const {
        if (!at_least(minimum)) return std::nullopt;
        return data_.read_u16(offset);
    }
    std::optional<int16_t> read_versioned_i16(size_t offset, uint16_t minimum) const {
        if (!at_least(minimum)) return std::nullopt;
        return data_.read_i16(offset);
    }

    FontData data_;
};

} // namespace read_fonts::tables::os2
