// Port of read-fonts-0.47.0/src/tables/glyf/outline/load.rs + plan.rs +
// scale.rs (the `Unscaled` path only).
//
// `usvg` draws outlines with `DrawOptions::default()` -> `ppem: None`, and
// `Scale26Dot6::new(None, upem)` sets `is_scaled = false`, so skrifa's scaler
// keeps font units and only round-trips them through 26.6 for the path sink.
// This port therefore reproduces the `Unscaled` scale, whose arithmetic the
// Rust tests assert equals `Scale26Dot6` at no size, without the 26.6 trip.
//
// Composite transforms still use the 16.16 fixed-point math FreeType uses, and
// the survey (`OutlinePlan::walk`) keeps the recursion, edge and point limits,
// so a glyph that Rust refuses is refused here too.
#include "tables/glyf/outline/load.hpp"

#include <tuple>
#include <utility>

namespace read_fonts::tables::glyf::outline {

namespace {

using read_fonts::types::Point;

/// Port of `limits::MAX_RECURSION_DEPTH`.
constexpr size_t MAX_RECURSION_DEPTH = 64;
/// Port of `limits::MAX_OUTLINE_POINTS`.
constexpr size_t MAX_OUTLINE_POINTS = size_t(UINT16_MAX) + 1;
/// Port of `limits::MAX_COMPOSITE_EDGES`.
constexpr size_t MAX_COMPOSITE_EDGES = 2048;

/// Port of `F26Dot6::from_i32` (a font unit becomes 26.6 raw bits).
constexpr int32_t f26dot6_from_i32(int32_t value) {
    return int32_t(uint32_t(value) << 6);
}

/// Port of `F26Dot6::to_i32` (`(bits + 32) >> 6`, i.e. round to a font unit).
constexpr int32_t f26dot6_to_i32(int32_t bits) { return int32_t(uint32_t(bits) + 32u) >> 6; }

/// Port of `Scale26Dot6::transform_points` in the unscaled arm: the points are
/// 26.6, so each coordinate goes back to font units for the 16.16 multiply and
/// forward to 26.6 afterwards. The old port fed the 26.6 bits straight in,
/// which scaled every component by 64.
void transform_points(std::span<Point<int32_t>> points, const Transform& transform) {
    const FixedTransform t(transform);
    for (auto& point : points) {
        const auto p = Point<font_types::Fixed>{
            font_types::Fixed::from_bits(f26dot6_to_i32(point.x)),
            font_types::Fixed::from_bits(f26dot6_to_i32(point.y))};
        const auto out_x = p.x * t.xx + p.y * t.xy;
        const auto out_y = p.x * t.yx + p.y * t.yy;
        point = Point<int32_t>{f26dot6_from_i32(out_x.to_bits()), f26dot6_from_i32(out_y.to_bits())};
    }
}

/// Port of `Scale26Dot6::component_offset` in the unscaled arm: the offset is
/// computed in font units, then converted to 26.6.
Point<int32_t> component_offset(Point<int32_t> offset, const Transform& transform,
                                bool scale_offset, std::optional<Point<font_types::Fixed>> delta) {
    int32_t x = offset.x;
    int32_t y = offset.y;
    if (scale_offset) {
        const FixedTransform t(transform);
        x = (font_types::Fixed::from_bits(x) * hypot_fixed(t.xx, t.xy)).to_bits();
        y = (font_types::Fixed::from_bits(y) * hypot_fixed(t.yy, t.yx)).to_bits();
    }
    if (delta) {
        // FreeType rounds off the fractional part of a composite's deltas.
        x += delta->x.to_i32();
        y += delta->y.to_i32();
    }
    return Point<int32_t>{f26dot6_from_i32(x), f26dot6_from_i32(y)};
}

/// Port of `OutlinePlan::walk`, minus the fields only buffer sizing reads.
struct Survey {
    size_t num_points = 0;
    size_t components = 0;
    /// Port of `OutlinePlan::has_overlaps`: set by `OVERLAP_SIMPLE` on a simple
    /// glyph and by `OVERLAP_COMPOUND` on a composite component.
    bool has_overlaps = false;

    /// Returns `false` where Rust reports `Error`.
    bool walk(const OutlineContext& context, const Glyph& glyph, size_t recurse_depth) {
        if (recurse_depth > MAX_RECURSION_DEPTH) return false;
        if (glyph.is_composite()) {
            for (const auto& component : glyph.components()) {
                if (component.flags.contains(CompositeGlyphFlags::OVERLAP_COMPOUND)) {
                    has_overlaps = true;
                }
                const auto loca_glyph = context.glyph(component.glyph);
                if (!loca_glyph) return false;
                if (loca_glyph->is_empty) continue;
                ++components;
                if (components > MAX_COMPOSITE_EDGES) return false;
                if (!walk(context, loca_glyph->glyph, recurse_depth + 1)) return false;
            }
        } else {
            has_overlaps |= glyph.has_overlapping_contours();
            num_points += glyph.num_points();
            if (num_points > MAX_OUTLINE_POINTS) return false;
        }
        return true;
    }
};

/// Port of `Pass` (the `S = Unscaled` monomorphisation).
class Pass {
public:
    Pass(const OutlineContext& context, Outline& out) : context_(context), out_(out) {}

    bool load(const std::optional<Glyph>& glyph, GlyphId gid, size_t recurse_depth) {
        if (recurse_depth > MAX_RECURSION_DEPTH) return false;
        setup_phantom_points(glyph, gid);
        if (!glyph) return load_empty(gid);
        if (glyph->is_composite()) return load_composite(*glyph, gid, recurse_depth);
        return load_simple(*glyph);
    }

    /// Port of `Pass::finish`: positions the outline relative to the left side
    /// bearing.
    void finish() {
        const int32_t x_shift = phantom_[0].x;
        if (x_shift != 0) {
            for (auto& point : out_.points) point.x = point.x - x_shift;
        }
    }

private:
    /// Port of `F26Dot6::from_i32`, applied to both components.
    static Point<int32_t> to_f26dot6(Point<int32_t> point) {
        return Point<int32_t>{f26dot6_from_i32(point.x), f26dot6_from_i32(point.y)};
    }

    /// Port of `Pass::setup_phantom_points`.
    void setup_phantom_points(const std::optional<Glyph>& glyph, GlyphId gid) {
        int32_t x_min = 0;
        int32_t y_max = 0;
        if (glyph) {
            x_min = glyph->x_min();
            y_max = glyph->y_max();
        }
        const auto [lsb, advance] = context_.h_metrics(gid);
        int32_t tsb = 0;
        int32_t vadvance = 0;
        if (const auto v = context_.v_metrics(gid)) {
            std::tie(tsb, vadvance) = *v;
        } else {
            const auto [ascent, descent] = context_.h_line_metrics();
            tsb = ascent - y_max;
            vadvance = ascent - descent;
        }
        // Port of `Scale26Dot6::phantom_from_font_units`, which is
        // `F26Dot6::from_bits`: the value keeps the *font unit* number in the
        // low bits until `scale_phantom` converts it. Converting here as well
        // would multiply by 64 twice, which is what the first version did.
        auto from = [](int32_t value) { return value; };
        // horizontal:
        phantom_[0] = Point<int32_t>{from(x_min - lsb), 0};
        phantom_[1] = Point<int32_t>{from(x_min - lsb + advance), 0};
        // vertical:
        phantom_[2] = Point<int32_t>{0, from(y_max + tsb)};
        phantom_[3] = Point<int32_t>{0, from(y_max + tsb - vadvance)};
    }

    /// Port of `Scale26Dot6::scale_phantom` at no size: the point is already in
    /// font units in the low bits, so it just becomes 26.6. Rust does this in
    /// the composite arm, before any component is loaded; the simple and empty
    /// arms do it inside `load_simple_points` / `load_empty_phantom`.
    void scale_phantom() {
        for (auto& point : phantom_) point = to_f26dot6(point);
    }

    bool load_empty(GlyphId gid) {
        (void)gid;
        // `Unscaled::load_empty_phantom` with no deltas still converts: a font
        // unit becomes 26.6. The old port left these in font units, so an
        // empty glyph reported its advance 64 times too small.
        scale_phantom();
        return true;
    }

    bool load_simple(const Glyph& glyph) {
        const size_t points_start = out_.points.size();
        const size_t point_count = glyph.num_points();

        // Port of `read_contours`: the end points must ascend.
        uint16_t previous = 0;
        for (uint16_t end_pt : glyph.end_pts_of_contours()) {
            if (end_pt < previous) return false;  // Malformed
            previous = end_pt;
            out_.contours.push_back(end_pt);
        }
        const size_t contours_start = out_.contours.size() - glyph.end_pts_of_contours().size();

        // Port of `read_points_and_phantom`: the glyph's points, then the
        // phantom points after them.
        std::vector<Point<int32_t>> points;
        std::vector<PointFlags> flags;
        if (!glyph.read_points(points, flags)) return false;
        if (points.size() != point_count) return false;
        // `load_simple_points` writes every point as 26.6, the glyph's own
        // coordinates included.
        for (auto& point : points) point = to_f26dot6(point);
        out_.points.insert(out_.points.end(), points.begin(), points.end());
        out_.flags.insert(out_.flags.end(), flags.begin(), flags.end());
        // `read_points_and_phantom` writes the phantom points into the glyph's
        // buffer at `point_count..`, but `Pass::load_simple` advances
        // `point_count` by the glyph's own points only. The four slots are
        // therefore scratch: the next component overwrites them, and the final
        // ones never reach the outline. Appending them here instead made them
        // part of the outline, so every component of a composite leaked four
        // off-curve points into its parent's contour range.
        scale_phantom();

        if (points_start != 0) {
            // Contour end points are read relative to this glyph, so shift
            // them into the outline's coordinate space.
            for (size_t i = contours_start; i < out_.contours.size(); ++i) {
                out_.contours[i] = uint16_t(out_.contours[i] + points_start);
            }
        }
        return true;
    }

    bool load_composite(const Glyph& glyph, GlyphId gid, size_t recurse_depth) {
        const size_t point_base = out_.points.size();
        // `Pass::load_composite` converts the composite's own phantom points
        // before loading any component.
        scale_phantom();
        size_t index = 0;
        for (const auto& component : glyph.components()) {
            (void)index;
            // Loading a component overwrites the phantom points, so save them
            // and restore unless the component says to keep its own.
            const auto phantom = phantom_;
            const size_t start_point = out_.points.size();

            const auto loca_glyph = context_.glyph(component.glyph);
            if (!loca_glyph) return false;  // MissingResource
            std::optional<Glyph> component_glyph;
            if (!loca_glyph->is_empty) component_glyph = loca_glyph->glyph;
            if (!load(component_glyph, component.glyph, recurse_depth + 1)) return false;
            const size_t end_point = out_.points.size();

            if (!component.flags.contains(CompositeGlyphFlags::USE_MY_METRICS)) {
                for (size_t i = 0; i < PHANTOM_POINT_COUNT; ++i) phantom_[i] = phantom[i];
            }

            const bool have_xform =
                component.flags.contains(CompositeGlyphFlags::WE_HAVE_A_SCALE) ||
                component.flags.contains(CompositeGlyphFlags::WE_HAVE_AN_X_AND_Y_SCALE) ||
                component.flags.contains(CompositeGlyphFlags::WE_HAVE_A_TWO_BY_TWO);
            if (have_xform) {
                transform_points(std::span<Point<int32_t>>(out_.points).subspan(
                                      start_point, end_point - start_point),
                                  component.transform);
            }

            Point<int32_t> offset;
            if (component.anchor.kind == Anchor::Kind::Offset) {
                const auto anchor_flags = component.flags.bits &
                                          uint16_t(CompositeGlyphFlags::SCALED_COMPONENT_OFFSET |
                                                   CompositeGlyphFlags::UNSCALED_COMPONENT_OFFSET);
                const bool scale_offset =
                    have_xform && anchor_flags == CompositeGlyphFlags::SCALED_COMPONENT_OFFSET;
                // `delta` is the component's gvar variation, which this port
                // never has.
                offset = component_offset(Point<int32_t>{component.anchor.x, component.anchor.y},
                                          component.transform, scale_offset, std::nullopt);
            } else {
                // `Anchor::Point`: the offset is the base point minus the
                // component's own point.
                const size_t base_ix = point_base + component.anchor.base;
                const size_t component_ix = start_point + component.anchor.component;
                if (base_ix >= out_.points.size() || component_ix >= out_.points.size()) return false;
                const auto base_point = out_.points[base_ix];
                const auto component_point = out_.points[component_ix];
                offset = Point<int32_t>{base_point.x - component_point.x,
                                        base_point.y - component_point.y};
            }
            if (offset.x != 0 || offset.y != 0) {
                for (size_t i = start_point; i < end_point; ++i) {
                    out_.points[i].x = out_.points[i].x + offset.x;
                    out_.points[i].y = out_.points[i].y + offset.y;
                }
            }
            ++index;
        }
        (void)gid;
        return true;
    }

    const OutlineContext& context_;
    Outline& out_;
    /// `std::array`, not a C array: `const auto phantom = phantom_;` has to
    /// copy the four points. With a C array it decays to a pointer, so the
    /// restore was a no-op and every composite reported its last component's
    /// advance.
    std::array<Point<int32_t>, PHANTOM_POINT_COUNT> phantom_{};

public:
    /// Port of `OutlineRef::phantom_points`.
    std::array<Point<int32_t>, PHANTOM_POINT_COUNT> phantom_points() const {
        std::array<Point<int32_t>, PHANTOM_POINT_COUNT> out{};
        for (size_t i = 0; i < PHANTOM_POINT_COUNT; ++i) out[i] = phantom_[i];
        return out;
    }
};

} // namespace

std::optional<Outline> load_outline(const OutlineContext& context, GlyphId gid,
                                   size_t recurse_depth) {
    // Port of `OutlinePlan::new`: the survey rejects what Rust rejects before
    // any point data is read.
    const auto root = context.glyph(gid);
    if (!root) return std::nullopt;  // MissingResource

    std::optional<Glyph> glyph_data;
    if (!root->is_empty) glyph_data = root->glyph;

    bool has_overlaps = false;
    if (glyph_data) {
        Survey survey;
        if (!survey.walk(context, *glyph_data, 0)) return std::nullopt;
        if (survey.num_points + PHANTOM_POINT_COUNT > MAX_OUTLINE_POINTS) return std::nullopt;
        has_overlaps = survey.has_overlaps;
    }

    Outline outline;
    Pass pass(context, outline);
    if (!pass.load(glyph_data, gid, recurse_depth)) return std::nullopt;
    pass.finish();
    // Port of `Outline::phantom`: the four points after loading, which are what
    // `adjusted_lsb` / `adjusted_advance_width` report.
    outline.phantom = pass.phantom_points();
    outline.has_overlaps = has_overlaps;
    return outline;
}

} // namespace read_fonts::tables::glyf::outline
