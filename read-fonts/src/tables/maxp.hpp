// Port of read-fonts-0.47.0/src/tables/maxp.rs (+
// generated/generated_maxp.rs).
//
// `usvg` only reads `num_glyphs` (through `Metrics::from_sfnt` and
// `fontdb`-adjacent code), but both the legacy `maxp` and the ISO `MAXP`
// variant are covered so the selection logic is identical.
#pragma once

#include <cstdint>
#include <optional>

#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts::tables::maxp {

/// Port of `Maxp` (`maxp` version 0.5/1.0).
class Maxp {
public:
    /// Port of `Maxp::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("maxp");
    /// Port of `Maxp::MIN_SIZE`: version + num_glyphs.
    static constexpr size_t MIN_SIZE = 6;

    static std::optional<Maxp> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Maxp maxp;
        maxp.data_ = data;
        return maxp;
    }

    /// 0x00005000 for version 0.5, 0x00010000 for version 1.0.
    font_types::Version16Dot16 version() const {
        return font_types::Version16Dot16::from_bits(*data_.read_u32(0));
    }
    /// The number of glyphs in the font.
    uint16_t num_glyphs() const { return *data_.read_u16(4); }

private:
    FontData data_;
};

/// Port of `MaxpExtended` (`MAXP`, ISO/IEC 14496-22:2026 §5.1.12).
class MaxpExtended {
public:
    /// Port of `MaxpExtended::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("MAXP");
    /// Port of `MaxpExtended::MIN_SIZE`: version + Uint24.
    static constexpr size_t MIN_SIZE = 7;

    static std::optional<MaxpExtended> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        MaxpExtended maxp;
        maxp.data_ = data;
        return maxp;
    }

    font_types::Version16Dot16 version() const {
        return font_types::Version16Dot16::from_bits(*data_.read_u32(0));
    }
    /// The glyph count, as a 24-bit value.
    uint32_t num_glyphs() const {
        const uint8_t* p = data_.bytes().data() + 4;
        return (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | uint32_t(p[2]);
    }

private:
    FontData data_;
};

/// Port of `SelectedMaxp`: `MAXP` wins over `maxp` when it parses.
class SelectedMaxp {
public:
    static SelectedMaxp original(const Maxp& table) {
        return SelectedMaxp{Kind::Original, table, MaxpExtended{}, table.num_glyphs()};
    }
    static SelectedMaxp extended(const MaxpExtended& table) {
        return SelectedMaxp{Kind::Extended, Maxp{}, table, table.num_glyphs()};
    }

    bool is_extended() const { return kind_ == Kind::Extended; }
    const Maxp& original() const { return original_; }
    const MaxpExtended& extended() const { return extended_; }

    /// Port of `SelectedMaxp::num_glyphs`.
    uint32_t num_glyphs() const { return num_glyphs_; }

private:
    enum class Kind { Original, Extended };
    SelectedMaxp(Kind kind, const Maxp& original, const MaxpExtended& extended, uint32_t count)
        : kind_(kind), original_(original), extended_(extended), num_glyphs_(count) {}

    Kind kind_ = Kind::Original;
    Maxp original_;
    MaxpExtended extended_;
    uint32_t num_glyphs_ = 0;
};

} // namespace read_fonts::tables::maxp
