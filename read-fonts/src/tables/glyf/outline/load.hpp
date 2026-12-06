// Port of read-fonts-0.47.0/src/tables/glyf/outline/load.rs + scale.rs
// (the `Unscaled` path only).
//
// `usvg` draws outlines with `DrawOptions::default()` -> `ppem: None`, and
// `Scale26Dot6::new(None, upem)` sets `is_scaled = false`. In that mode every
// coordinate stays in font units, so this port keeps only the unscaled
// arithmetic: no hinting, no gvar, no 26.6 round trip. Composite transforms
// still run through the same 16.16 fixed-point math FreeType uses, which is
// what makes composite glyphs match.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

#include "tables/glyf.hpp"
#include "tables/glyf/outline/path.hpp"

namespace read_fonts::tables::glyf::outline {

/// An outline loaded in font units (port of `Outline<Unscaled>`).
struct Outline {
    std::vector<types::Point<int32_t>> points;
    std::vector<PointFlags> flags;
    /// Contour end points, in point indices.
    std::vector<uint16_t> contours;
    /// Port of `OutlineRef::phantom_points`, as 26.6 raw values.
    std::array<types::Point<int32_t>, PHANTOM_POINT_COUNT> phantom{};
    /// Port of `OutlinePlan::has_overlaps`.
    bool has_overlaps = false;

    /// Port of `OutlineRef::adjusted_lsb` (`S::Coord` is `F26Dot6` here, so
    /// the reported value is the 26.6 bit pattern).
    int32_t adjusted_lsb_bits() const { return phantom[0].x; }
    /// Port of `OutlineRef::adjusted_advance_width`, in 26.6 bits.
    int32_t adjusted_advance_width_bits() const { return phantom[1].x - phantom[0].x; }
    /// `adjusted_lsb().to_f32()`: 26.6 bits to a float in font units.
    float adjusted_lsb() const { return float(phantom[0].x) * (1.0f / 64.0f); }
    /// `adjusted_advance_width().to_f32()`.
    float adjusted_advance_width() const {
        return float(phantom[1].x - phantom[0].x) * (1.0f / 64.0f);
    }

    /// Port of `Outline::to_path`.
    bool to_path(PathContourStart start, PathSink& sink) const {
        return outline_to_path(points, flags, contours, start, sink);
    }
};

/// Port of `OutlineContext`. `glyph` returns `nullopt` where Rust's
/// `Option<LocaGlyph>` is `None` (a missing resource, an error) and a
/// `LocaGlyph` whose `is_empty` is true where the glyph has no outline.
class OutlineContext {
public:
    virtual ~OutlineContext() = default;

    /// Returns the glyph with the given identifier.
    virtual std::optional<LocaGlyph> glyph(GlyphId gid) const = 0;

    /// Left side bearing and advance width, in font units.
    virtual std::tuple<int32_t, int32_t> h_metrics(GlyphId gid) const = 0;

    /// Top side bearing and vertical advance, in font units.
    virtual std::optional<std::tuple<int32_t, int32_t>> v_metrics(GlyphId gid) const {
        (void)gid;
        return std::nullopt;
    }

    /// Ascender and descender of the horizontal line, in font units.
    virtual std::tuple<int32_t, int32_t> h_line_metrics() const = 0;
};

/// Loads `gid` and its components into an outline, in font units.
///
/// Returns `nullopt` where Rust reports `Error`.
std::optional<Outline> load_outline(const OutlineContext& context, GlyphId gid,
                                    size_t recurse_depth = 0);

/// Port of `FixedTransform` (a component's 2x2 matrix in 16.16).
struct FixedTransform {
    font_types::Fixed xx, yx, xy, yy;

    explicit FixedTransform(const Transform& t) {
        auto widen = [](font_types::F2Dot14 v) {
            return font_types::Fixed::from_bits(int32_t(v.bits) * 4);
        };
        xx = widen(t.xx);
        yx = widen(t.yx);
        xy = widen(t.xy);
        yy = widen(t.yy);
    }
};

/// Port of `hypot_fixed`.
inline font_types::Fixed hypot_fixed(font_types::Fixed a, font_types::Fixed b) {
    // Rust: `a.to_bits().abs()` on i32.
    int32_t ab = a.bits < 0 ? -a.bits : a.bits;
    int32_t bb = b.bits < 0 ? -b.bits : b.bits;
    return font_types::Fixed::from_bits(ab > bb ? ab + ((3 * bb) >> 3) : bb + ((3 * ab) >> 3));
}

} // namespace read_fonts::tables::glyf::outline
