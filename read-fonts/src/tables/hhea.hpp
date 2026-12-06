// Port of read-fonts-0.47.0/src/tables/hhea.rs (+\n// generated/generated_hhea.rs).
//
// The layout is 36 bytes: a `MajorMinor` version, three `FWord`s, a `UfWord`,
// three more `FWord`s, eight `i16`s and `number_of_h_metrics`. `HHEA` holds the
// same fields with a `u32` metric count.
#pragma once

#include <cstdint>
#include <optional>

#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts::tables::hhea {

/// Port of `Hhea` (the `hhea` table).
class Hhea {
public:
    /// Port of `Hhea::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("hhea");
    /// Port of `Hhea::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 36;

    static std::optional<Hhea> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Hhea hhea;
        hhea.data_ = data;
        return hhea;
    }

    font_types::MajorMinor version() const {
        return font_types::MajorMinor{*data_.read_u16(0), *data_.read_u16(2)};
    }
    int16_t ascender() const { return *data_.read_i16(4); }
    int16_t descender() const { return *data_.read_i16(6); }
    int16_t line_gap() const { return *data_.read_i16(8); }
    uint16_t advance_width_max() const { return *data_.read_u16(10); }
    int16_t min_left_side_bearing() const { return *data_.read_i16(12); }
    int16_t min_right_side_bearing() const { return *data_.read_i16(14); }
    int16_t x_max_extent() const { return *data_.read_i16(16); }
    int16_t caret_slope_rise() const { return *data_.read_i16(18); }
    int16_t caret_slope_run() const { return *data_.read_i16(20); }
    int16_t caret_offset() const { return *data_.read_i16(22); }
    int16_t reserved1() const { return *data_.read_i16(24); }
    int16_t reserved2() const { return *data_.read_i16(26); }
    int16_t reserved3() const { return *data_.read_i16(28); }
    int16_t reserved4() const { return *data_.read_i16(30); }
    int16_t metric_data_format() const { return *data_.read_i16(32); }
    /// Number of long metric records in `hmtx`.
    uint16_t number_of_h_metrics() const { return *data_.read_u16(34); }

private:
    FontData data_;
};

/// Port of `HheaExtended` (`HHEA`, ISO/IEC 14496-22:2026).
///
/// The only difference from `Hhea` is the widened `number_of_h_metrics`.
class HheaExtended {
public:
    /// Port of `HheaExtended::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("HHEA");
    /// Port of `HheaExtended::MIN_SIZE`: 36 bytes with a `u32` count.
    static constexpr size_t MIN_SIZE = 38;

    static std::optional<HheaExtended> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        HheaExtended hhea;
        hhea.data_ = data;
        return hhea;
    }

    font_types::MajorMinor version() const {
        return font_types::MajorMinor{*data_.read_u16(0), *data_.read_u16(2)};
    }
    int16_t ascender() const { return *data_.read_i16(4); }
    int16_t descender() const { return *data_.read_i16(6); }
    int16_t line_gap() const { return *data_.read_i16(8); }
    uint16_t advance_width_max() const { return *data_.read_u16(10); }
    int16_t min_left_side_bearing() const { return *data_.read_i16(12); }
    int16_t min_right_side_bearing() const { return *data_.read_i16(14); }
    int16_t x_max_extent() const { return *data_.read_i16(16); }
    int16_t caret_slope_rise() const { return *data_.read_i16(18); }
    int16_t caret_slope_run() const { return *data_.read_i16(20); }
    int16_t caret_offset() const { return *data_.read_i16(22); }
    int16_t reserved1() const { return *data_.read_i16(24); }
    int16_t reserved2() const { return *data_.read_i16(26); }
    int16_t reserved3() const { return *data_.read_i16(28); }
    int16_t reserved4() const { return *data_.read_i16(30); }
    int16_t metric_data_format() const { return *data_.read_i16(32); }
    /// Number of long metric records in `HMTX`.
    uint32_t number_of_h_metrics() const { return *data_.read_u32(34); }

private:
    FontData data_;
};

/// Port of `SelectedHhea`: `HHEA` wins over `hhea` when it parses.
class SelectedHhea {
public:
    static SelectedHhea original(const Hhea& table) {
        return SelectedHhea{Kind::Original, table, HheaExtended{}};
    }
    static SelectedHhea extended(const HheaExtended& table) {
        return SelectedHhea{Kind::Extended, Hhea{}, table};
    }

    bool is_extended() const { return kind_ == Kind::Extended; }
    const Hhea& original() const { return original_; }
    const HheaExtended& extended() const { return extended_; }

    font_types::MajorMinor version() const {
        return is_extended() ? extended_.version() : original_.version();
    }
    int16_t ascender() const {
        return is_extended() ? extended_.ascender() : original_.ascender();
    }
    int16_t descender() const {
        return is_extended() ? extended_.descender() : original_.descender();
    }
    int16_t line_gap() const {
        return is_extended() ? extended_.line_gap() : original_.line_gap();
    }
    uint16_t advance_width_max() const {
        return is_extended() ? extended_.advance_width_max() : original_.advance_width_max();
    }
    int16_t min_left_side_bearing() const {
        return is_extended() ? extended_.min_left_side_bearing()
                             : original_.min_left_side_bearing();
    }
    int16_t min_right_side_bearing() const {
        return is_extended() ? extended_.min_right_side_bearing()
                             : original_.min_right_side_bearing();
    }
    int16_t x_max_extent() const {
        return is_extended() ? extended_.x_max_extent() : original_.x_max_extent();
    }
    int16_t caret_slope_rise() const {
        return is_extended() ? extended_.caret_slope_rise() : original_.caret_slope_rise();
    }
    int16_t caret_slope_run() const {
        return is_extended() ? extended_.caret_slope_run() : original_.caret_slope_run();
    }
    int16_t caret_offset() const {
        return is_extended() ? extended_.caret_offset() : original_.caret_offset();
    }
    int16_t metric_data_format() const {
        return is_extended() ? extended_.metric_data_format() : original_.metric_data_format();
    }
    /// Port of `SelectedHhea::number_of_h_metrics`.
    uint32_t number_of_h_metrics() const {
        return is_extended() ? extended_.number_of_h_metrics()
                             : uint32_t(original_.number_of_h_metrics());
    }

private:
    enum class Kind { Original, Extended };
    SelectedHhea(Kind kind, const Hhea& original, const HheaExtended& extended)
        : kind_(kind), original_(original), extended_(extended) {}

    Kind kind_ = Kind::Original;
    Hhea original_;
    HheaExtended extended_;
};

} // namespace read_fonts::tables::hhea
