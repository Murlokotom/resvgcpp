// Port of read-fonts-0.47.0/src/tables/vhea.rs (+\n// generated/generated_vhea.rs).
//
// Same 36-byte layout as `hhea`, except the version is a `Version16Dot16` and
// the trailing count is `number_of_long_ver_metrics`. `VHEA` stores
// `advance_height_max` as a signed `FWord`, which Rust reads back as a `UfWord`
// (a plain bit reinterpretation).
#pragma once

#include <cstdint>
#include <optional>

#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts::tables::vhea {

/// Port of `Vhea`.
class Vhea {
public:
    /// Port of `Vhea::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("vhea");
    /// Port of `Vhea::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 36;

    static std::optional<Vhea> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Vhea vhea;
        vhea.data_ = data;
        return vhea;
    }

    font_types::Version16Dot16 version() const {
        return font_types::Version16Dot16::from_bits(*data_.read_u32(0));
    }
    int16_t ascender() const { return *data_.read_i16(4); }
    int16_t descender() const { return *data_.read_i16(6); }
    int16_t line_gap() const { return *data_.read_i16(8); }
    uint16_t advance_height_max() const { return *data_.read_u16(10); }
    int16_t min_top_side_bearing() const { return *data_.read_i16(12); }
    int16_t min_bottom_side_bearing() const { return *data_.read_i16(14); }
    int16_t y_max_extent() const { return *data_.read_i16(16); }
    int16_t caret_slope_rise() const { return *data_.read_i16(18); }
    int16_t caret_slope_run() const { return *data_.read_i16(20); }
    int16_t caret_offset() const { return *data_.read_i16(22); }
    int16_t reserved1() const { return *data_.read_i16(24); }
    int16_t reserved2() const { return *data_.read_i16(26); }
    int16_t reserved3() const { return *data_.read_i16(28); }
    int16_t reserved4() const { return *data_.read_i16(30); }
    int16_t metric_data_format() const { return *data_.read_i16(32); }
    uint16_t number_of_long_ver_metrics() const { return *data_.read_u16(34); }

private:
    FontData data_;
};

/// Port of `VheaExtended` (`VHEA`, ISO/IEC 14496-22:2026).
class VheaExtended {
public:
    /// Port of `VheaExtended::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("VHEA");
    /// Port of `VheaExtended::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 38;

    static std::optional<VheaExtended> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        VheaExtended vhea;
        vhea.data_ = data;
        return vhea;
    }

    font_types::Version16Dot16 version() const {
        return font_types::Version16Dot16::from_bits(*data_.read_u32(0));
    }
    int16_t ascender() const { return *data_.read_i16(4); }
    int16_t descender() const { return *data_.read_i16(6); }
    int16_t line_gap() const { return *data_.read_i16(8); }
    /// Stored as a signed `FWord`; Rust reinterprets it as a `UfWord`.
    int16_t advance_height_max() const { return *data_.read_i16(10); }
    int16_t min_top_side_bearing() const { return *data_.read_i16(12); }
    int16_t min_bottom_side_bearing() const { return *data_.read_i16(14); }
    int16_t y_max_extent() const { return *data_.read_i16(16); }
    int16_t caret_slope_rise() const { return *data_.read_i16(18); }
    int16_t caret_slope_run() const { return *data_.read_i16(20); }
    int16_t caret_offset() const { return *data_.read_i16(22); }
    int16_t reserved1() const { return *data_.read_i16(24); }
    int16_t reserved2() const { return *data_.read_i16(26); }
    int16_t reserved3() const { return *data_.read_i16(28); }
    int16_t reserved4() const { return *data_.read_i16(30); }
    int16_t metric_data_format() const { return *data_.read_i16(32); }
    uint32_t number_of_long_ver_metrics() const { return *data_.read_u32(34); }

private:
    FontData data_;
};

/// Port of `SelectedVhea`: `VHEA` wins over `vhea` when it parses.
class SelectedVhea {
public:
    static SelectedVhea original(const Vhea& table) {
        return SelectedVhea{Kind::Original, table, VheaExtended{}};
    }
    static SelectedVhea extended(const VheaExtended& table) {
        return SelectedVhea{Kind::Extended, Vhea{}, table};
    }

    bool is_extended() const { return kind_ == Kind::Extended; }
    const Vhea& original() const { return original_; }
    const VheaExtended& extended() const { return extended_; }

    font_types::Version16Dot16 version() const {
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
    /// Port of `SelectedVhea::advance_height_max`.
    uint16_t advance_height_max() const {
        if (is_extended()) {
            return uint16_t(extended_.advance_height_max());
        }
        return original_.advance_height_max();
    }
    int16_t min_top_side_bearing() const {
        return is_extended() ? extended_.min_top_side_bearing()
                             : original_.min_top_side_bearing();
    }
    int16_t min_bottom_side_bearing() const {
        return is_extended() ? extended_.min_bottom_side_bearing()
                             : original_.min_bottom_side_bearing();
    }
    int16_t y_max_extent() const {
        return is_extended() ? extended_.y_max_extent() : original_.y_max_extent();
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
    /// Port of `SelectedVhea::number_of_long_ver_metrics`.
    uint32_t number_of_long_ver_metrics() const {
        return is_extended() ? extended_.number_of_long_ver_metrics()
                             : uint32_t(original_.number_of_long_ver_metrics());
    }

private:
    enum class Kind { Original, Extended };
    SelectedVhea(Kind kind, const Vhea& original, const VheaExtended& extended)
        : kind_(kind), original_(original), extended_(extended) {}

    Kind kind_ = Kind::Original;
    Vhea original_;
    VheaExtended extended_;
};

} // namespace read_fonts::tables::vhea
