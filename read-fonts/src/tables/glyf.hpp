// Port of read-fonts-0.47.0/src/tables/glyf.rs (the subset `usvg` needs).
//
// `usvg` only draws outlines with `DrawOptions::default()` (`ppem: None`), so
// every coordinate stays in font units and no hinting or variation machinery
// runs. The port keeps the same parsing (including cubic and 24-bit-GID
// composites) and the same `PointFlags` semantics, which the path conversion
// depends on.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "fixed.hpp"
#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::glyf {

using font_types::F2Dot14;
using font_types::F26Dot6;
using font_types::Fixed;
using read_fonts::types::GlyphId;
using read_fonts::types::Point;

/// Port of `PHANTOM_POINT_COUNT`.
inline constexpr size_t PHANTOM_POINT_COUNT = 4;

/// Port of `SimpleGlyphFlags`.
struct SimpleGlyphFlags {
    uint8_t bits = 0;

    static constexpr uint8_t ON_CURVE_POINT = 0x01;
    static constexpr uint8_t X_SHORT_VECTOR = 0x02;
    static constexpr uint8_t Y_SHORT_VECTOR = 0x04;
    static constexpr uint8_t REPEAT_FLAG = 0x08;
    static constexpr uint8_t X_IS_SAME_OR_POSITIVE_X_SHORT_VECTOR = 0x10;
    static constexpr uint8_t Y_IS_SAME_OR_POSITIVE_Y_SHORT_VECTOR = 0x20;
    static constexpr uint8_t OVERLAP_SIMPLE = 0x40;
    static constexpr uint8_t CUBIC = 0x80;

    bool contains(uint8_t mask) const { return (bits & mask) != 0; }
};

/// Port of `PointFlags`.
struct PointFlags {
    uint8_t bits = 0;

    static constexpr uint8_t ON_CURVE = SimpleGlyphFlags::ON_CURVE_POINT;
    static constexpr uint8_t OFF_CURVE_CUBIC = SimpleGlyphFlags::CUBIC;
    static constexpr uint8_t CURVE_MASK = ON_CURVE | OFF_CURVE_CUBIC;

    static constexpr PointFlags on_curve() { return PointFlags{ON_CURVE}; }
    static constexpr PointFlags off_curve_quad() { return PointFlags{0}; }
    static constexpr PointFlags off_curve_cubic() { return PointFlags{OFF_CURVE_CUBIC}; }
    static constexpr PointFlags from_bits(uint8_t b) { return PointFlags{uint8_t(b & CURVE_MASK)}; }

    constexpr bool is_on_curve() const { return (bits & ON_CURVE) != 0; }
    constexpr bool is_off_curve_quad() const { return (bits & CURVE_MASK) == 0; }
    constexpr bool is_off_curve_cubic() const { return (bits & CURVE_MASK) == OFF_CURVE_CUBIC; }
    constexpr PointFlags without_markers() const { return PointFlags{uint8_t(bits & CURVE_MASK)}; }
};

/// Port of `CompositeGlyphFlags`.
struct CompositeGlyphFlags {
    uint16_t bits = 0;

    static constexpr uint16_t ARG_1_AND_2_ARE_WORDS = 0x0001;
    static constexpr uint16_t ARGS_ARE_XY_VALUES = 0x0002;
    static constexpr uint16_t ROUND_XY_TO_GRID = 0x0004;
    static constexpr uint16_t WE_HAVE_A_SCALE = 0x0008;
    static constexpr uint16_t MORE_COMPONENTS = 0x0020;
    static constexpr uint16_t WE_HAVE_AN_X_AND_Y_SCALE = 0x0040;
    static constexpr uint16_t WE_HAVE_A_TWO_BY_TWO = 0x0080;
    static constexpr uint16_t WE_HAVE_INSTRUCTIONS = 0x0100;
    static constexpr uint16_t USE_MY_METRICS = 0x0200;
    static constexpr uint16_t SCALED_COMPONENT_OFFSET = 0x0800;
    static constexpr uint16_t UNSCALED_COMPONENT_OFFSET = 0x1000;
    /// Port of `CompositeGlyphFlags::OVERLAP_COMPOUND`.
    static constexpr uint16_t OVERLAP_COMPOUND = 0x0400;
    static constexpr uint16_t GID_IS_24_BIT = 0x4000;

    bool contains(uint16_t mask) const { return (bits & mask) != 0; }
    uint16_t operator&(uint16_t mask) const { return uint16_t(bits & mask); }
};

/// Port of `Transform` (a composite component's 2x2 matrix).
struct Transform {
    F2Dot14 xx = F2Dot14::from_bits(0x4000);
    F2Dot14 yx = F2Dot14::from_bits(0);
    F2Dot14 xy = F2Dot14::from_bits(0);
    F2Dot14 yy = F2Dot14::from_bits(0x4000);
};

/// Port of `Anchor`.
struct Anchor {
    enum class Kind { Offset, Point } kind = Kind::Offset;
    int16_t x = 0;
    int16_t y = 0;
    uint16_t base = 0;
    uint16_t component = 0;

    static Anchor offset(int16_t x, int16_t y) { return {Kind::Offset, x, y, 0, 0}; }
    static Anchor point(uint16_t base, uint16_t component) {
        return {Kind::Point, 0, 0, base, component};
    }
};

/// Port of `Component`.
struct Component {
    CompositeGlyphFlags flags;
    GlyphId glyph;
    Anchor anchor;
    Transform transform;
};

/// Port of `read-fonts`'s `Glyph` enum (simple or composite), reading from the
/// `glyf` slice a `loca` entry selects.
class Glyph {
public:
    /// Port of `Glyph::number_of_contours`/`is_composite`.
    bool is_composite() const { return number_of_contours_ < 0; }

    /// Port of `SimpleGlyph::has_overlapping_contours`: the `OVERLAP_SIMPLE`
    /// bit of the glyph's first flag byte.
    bool has_overlapping_contours() const;

    /// Port of `Glyph::read`.
    static std::optional<Glyph> read(std::span<const uint8_t> data);

    /// Port of `SimpleGlyph::num_points`.
    size_t num_points() const;

    /// Port of `SimpleGlyph::end_pts_of_contours`.
    std::span<const uint16_t> end_pts_of_contours() const { return end_pts_; }

    /// Port of `Glyph::x_min`/`y_min`/`x_max`/`y_max` (unused by the port, kept
    /// so the header fields are validated the same way).
    int16_t x_min() const { return x_min_; }
    int16_t y_min() const { return y_min_; }
    int16_t x_max() const { return x_max_; }
    int16_t y_max() const { return y_max_; }

    /// Port of `SimpleGlyph::read_points_fast`, with `C = i32`.
    ///
    /// Reads `n_points` points into `points` and leaves curve flags in `flags`.
    bool read_points(std::vector<Point<int32_t>>& points, std::vector<PointFlags>& flags) const;

    /// Port of `CompositeGlyph::components`.
    std::vector<Component> components() const;

    /// The raw glyph bytes (port of `glyph_data()`), used by the points reader.
    std::span<const uint8_t> glyph_data() const { return data_; }
    std::span<const uint8_t> component_data() const { return data_.subspan(10); }

    int16_t number_of_contours() const { return number_of_contours_; }

private:
    std::span<const uint8_t> data_;
    int16_t number_of_contours_ = 0;
    int16_t x_min_ = 0, y_min_ = 0, x_max_ = 0, y_max_ = 0;
    /// Contour end points, already decoded (Rust reads them lazily into a
    /// `LazyArray16`; the port decodes once).
    std::vector<uint16_t> end_pts_;
};

/// Port of `Glyf` (the `glyf` table's raw bytes).
///
/// `usvg` never reads the table through this type more than to hand the slice
/// to `Loca::get`, so the port keeps the table data and the `MIN_SIZE` check.
class Glyf {
public:
    /// Port of `Glyf::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("glyf");
    /// Port of `Glyf::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 0;

    /// Port of `Glyf::read` (any data, including empty, is accepted).
    static Glyf read(const FontData& data) {
        Glyf glyf;
        glyf.data_ = data;
        return glyf;
    }

    /// Port of `offset_data()`.
    const read_fonts::FontData& offset_data() const { return data_; }

private:
    read_fonts::FontData data_;
};

/// Port of `LocaGlyph`.
struct LocaGlyph {
    /// Port of the `LocaGlyph::Empty` variant: `true` means the glyph has no
    /// outline, and `glyph` is then a default (unreadable) `Glyph`.
    bool is_empty = true;
    Glyph glyph;

    /// Port of `LocaGlyph::glyph`.
    const Glyph* glyph_data() const { return is_empty ? nullptr : &glyph; }
    /// Port of `LocaGlyph::into_glyph`.
    std::optional<Glyph> into_glyph() const {
        if (is_empty) return std::nullopt;
        return glyph;
    }
};

/// Port of `Loca` (short/long offsets into `glyf`).
///
/// The table is not validated up front: `read_array` failures are reported at
/// lookup time, so a truncated `loca` is simply missing offsets.
class Loca {
public:
    /// Port of `Loca::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("loca");
    /// Port of `Loca::read` (`ReadArgs = bool`).
    static Loca read(const read_fonts::FontData& data, bool is_long);

    /// Port of `Loca::len`.
    size_t len() const;
    /// Port of `Loca::is_empty`.
    bool is_empty() const { return len() == 0; }

    /// Port of `Loca::get_raw`.
    std::optional<uint32_t> get_raw(size_t idx) const;

    /// Port of `Loca::get`.
    std::optional<LocaGlyph> get(GlyphId gid, const Glyf& glyf) const;

private:
    read_fonts::FontData data_;
    bool is_long_ = false;
    /// `true` where Rust's `read_array` would answer `InvalidArrayLen`, which
    /// makes the table unusable (`ReadError`) rather than partially readable.
    bool invalid_ = false;
};

} // namespace read_fonts::tables::glyf
