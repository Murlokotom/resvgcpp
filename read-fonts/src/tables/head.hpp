// Port of read-fonts-0.47.0/src/tables/head.rs (+
// generated/generated_head.rs).
//
// The generated reader only checks `MIN_SIZE`; every field access below is a
// bounds-checked read of the same offset. `read` therefore maps
// `ReadError::OutOfBounds` to `nullopt`, which callers treat as "no head
// table" exactly like Rust's `TableIsMissing` fallbacks.
#pragma once

#include <cstdint>
#include <optional>

#include "fixed.hpp"
#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts::tables::head {

/// Port of `Flags` (the `head` bit field).
struct Flags {
    uint16_t bits = 0;

    static constexpr uint16_t BASELINE_AT_Y_0 = 0x0001;
    static constexpr uint16_t LSB_AT_X_0 = 0x0002;
    static constexpr uint16_t INSTRUCTIONS_MAY_DEPEND_ON_POINT_SIZE = 0x0004;
    static constexpr uint16_t FORCE_INTEGER_PPEM = 0x0008;
    static constexpr uint16_t INSTRUCTIONS_MAY_ALTER_ADVANCE_WIDTH = 0x0010;
    static constexpr uint16_t LOSSLESS_TRANSFORMED_FONT_DATA = 0x0800;
    static constexpr uint16_t CONVERTED_FONT = 0x1000;
    static constexpr uint16_t OPTIMIZED_FOR_CLEARTYPE = 0x2000;
    static constexpr uint16_t LAST_RESORT_FONT = 0x4000;

    bool contains(uint16_t mask) const { return (bits & mask) != 0; }
};

/// Port of `MacStyle`.
struct MacStyle {
    uint16_t bits = 0;

    static constexpr uint16_t BOLD = 0x0001;
    static constexpr uint16_t ITALIC = 0x0002;
    static constexpr uint16_t UNDERLINE = 0x0004;
    static constexpr uint16_t OUTLINE = 0x0008;
    static constexpr uint16_t SHADOW = 0x0010;
    static constexpr uint16_t CONDENSED = 0x0020;
    static constexpr uint16_t EXTENDED = 0x0040;

    bool contains(uint16_t mask) const { return (bits & mask) != 0; }
};

/// Port of `Head`.
class Head {
public:
    /// Port of `Head::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("head");
    /// Port of `Head::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 54;

    /// Port of `Head::read`.
    static std::optional<Head> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Head head;
        head.data_ = data;
        return head;
    }

    /// Version number of the font header table, set to (1, 0).
    font_types::MajorMinor version() const {
        return font_types::MajorMinor{*data_.read_u16(0), *data_.read_u16(2)};
    }
    /// Set by font manufacturer.
    font_types::Fixed font_revision() const {
        return font_types::Fixed::from_bits(int32_t(*data_.read_u32(4)));
    }
    uint32_t checksum_adjustment() const { return *data_.read_u32(8); }
    /// 0x5F0F3CF5
    uint32_t magic_number() const { return *data_.read_u32(12); }
    Flags flags() const { return Flags{*data_.read_u16(16)}; }
    /// Valid range is 16 to 16384.
    uint16_t units_per_em() const { return *data_.read_u16(18); }
    int16_t x_min() const { return *data_.read_i16(36); }
    int16_t y_min() const { return *data_.read_i16(38); }
    int16_t x_max() const { return *data_.read_i16(40); }
    int16_t y_max() const { return *data_.read_i16(42); }
    MacStyle mac_style() const { return MacStyle{*data_.read_u16(44)}; }
    uint16_t lowest_rec_ppem() const { return *data_.read_u16(46); }
    int16_t font_direction_hint() const { return *data_.read_i16(48); }
    /// 0 for short offsets (Offset16), 1 for long (Offset32).
    int16_t index_to_loc_format() const { return *data_.read_i16(50); }
    /// 0 for current format.
    int16_t glyph_data_format() const { return *data_.read_i16(52); }

private:
    FontData data_;
};

} // namespace read_fonts::tables::head
