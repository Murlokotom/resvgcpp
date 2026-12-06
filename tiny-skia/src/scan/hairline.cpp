#include "scan/hairline.hpp"
#include "line_clipper.hpp"
#include "fixed_point.hpp"
#include "path_geometry.hpp"
#include "math.hpp"
#include "scalar.hpp"
#include "lib.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <array>
#include <utility>
#include <limits>
#include <optional>

namespace tiny_skia::scan::hairline {

using tiny_skia_path::PathVerb;

static constexpr float FLOAT_PI = 3.14159265f;
static constexpr uint8_t MAX_CUBIC_SUBDIVIDE_LEVEL = 9;
static constexpr uint8_t MAX_QUAD_SUBDIVIDE_LEVEL = 5;

static inline float half_f32(float v) { return v * 0.5f; }

static int32_t saturate_cast_i32_from_f32(float v) {
    if (std::isnan(v)) return 0;
    if (v >= static_cast<float>(std::numeric_limits<int32_t>::max())) return std::numeric_limits<int32_t>::max();
    if (v <= static_cast<float>(std::numeric_limits<int32_t>::min())) return std::numeric_limits<int32_t>::min();
    return static_cast<int32_t>(v);
}

static bool geometric_overlap(const Rect& a, const Rect& b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}

static bool geometric_contains(const Rect& outer, const Rect& inner) {
    return inner.right() <= outer.right() && inner.left() >= outer.left() &&
           inner.bottom() <= outer.bottom() && inner.top() >= outer.top();
}

static void hair_line_rgn(const Point* points, size_t count, const ScreenIntRect* clip, Blitter* blitter) {
    const float maxv = 32767.0f;
    auto fixed_bounds = *Rect::from_ltrb(-maxv, -maxv, maxv, maxv);

    std::optional<Rect> clip_bounds;
    if (clip) clip_bounds = clip->to_rect();

    for (size_t i = 0; i + 1 < count; ++i) {
        Point pts[2] = {Point::zero(), Point::zero()};
        Point seg[2] = {points[i], points[i + 1]};

        if (!line_clipper::intersect(seg, fixed_bounds, pts)) continue;

        if (clip_bounds) {
            Point tmp[2] = {pts[0], pts[1]};
            if (!line_clipper::intersect(tmp, *clip_bounds, pts)) continue;
        }

        int32_t x0 = fdot6::from_f32(pts[0].x);
        int32_t y0 = fdot6::from_f32(pts[0].y);
        int32_t x1 = fdot6::from_f32(pts[1].x);
        int32_t y1 = fdot6::from_f32(pts[1].y);

        assert(fdot6::can_convert_to_fdot16(x0));
        assert(fdot6::can_convert_to_fdot16(y0));
        assert(fdot6::can_convert_to_fdot16(x1));
        assert(fdot6::can_convert_to_fdot16(y1));

        int32_t dx = x1 - x0;
        int32_t dy = y1 - y0;

        if (std::abs(dx) > std::abs(dy)) {
            if (x0 > x1) { std::swap(x0, x1); std::swap(y0, y1); }
            int32_t ix0 = fdot6::round(x0);
            int32_t ix1 = fdot6::round(x1);
            if (ix0 == ix1) continue;

            int32_t slope = fdot16::div(dy, dx);
            int32_t start_y = fdot6::to_fdot16(y0) + ((slope * ((32 - x0) & 63)) >> 6);

            int32_t max_y = clip_bounds ? fdot16::from_f32(clip_bounds->bottom()) : std::numeric_limits<int32_t>::max();

            assert(ix0 < ix1);
            for (;;) {
                if (ix0 >= 0 && start_y >= 0 && start_y < max_y) {
                    blitter->blit_h(static_cast<uint32_t>(ix0), static_cast<uint32_t>(start_y >> 16), LENGTH_U32_ONE);
                }
                start_y += slope;
                ix0 += 1;
                if (ix0 >= ix1) break;
            }
        } else {
            if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
            int32_t iy0 = fdot6::round(y0);
            int32_t iy1 = fdot6::round(y1);
            if (iy0 == iy1) continue;

            int32_t slope = fdot16::div(dx, dy);
            int32_t start_x = fdot6::to_fdot16(x0) + ((slope * ((32 - y0) & 63)) >> 6);

            assert(iy0 < iy1);
            for (;;) {
                if (start_x >= 0 && iy0 >= 0) {
                    blitter->blit_h(static_cast<uint32_t>(start_x >> 16), static_cast<uint32_t>(iy0), LENGTH_U32_ONE);
                }
                start_x += slope;
                iy0 += 1;
                if (iy0 >= iy1) break;
            }
        }
    }
}

static void extend_pts(LineCap line_cap, PathVerb prev_verb, std::optional<PathVerb> next_verb, Point* points, size_t count) {
    assert(count > 0);
    assert(line_cap != LineCap::Butt);

    float cap_outset = (line_cap == LineCap::Square) ? 0.5f : (FLOAT_PI / 8.0f);
    if (prev_verb == PathVerb::Move) {
        Point first = points[0];
        size_t offset = 0;
        size_t controls = count - 1;
        Point tangent = Point::zero();
        for (;;) {
            offset += 1;
            tangent = first - points[offset];
            if (!tangent.is_zero()) break;
            controls -= 1;
            if (controls == 0) break;
        }
        if (tangent.is_zero()) {
            tangent = Point::from_xy(1.0f, 0.0f);
            controls = count - 1;
        } else {
            tangent.normalize();
        }
        offset = 0;
        for (;;) {
            points[offset].x += tangent.x * cap_outset;
            points[offset].y += tangent.y * cap_outset;
            offset += 1;
            controls += 1;
            if (controls >= count) break;
        }
    }

    bool is_end = !next_verb.has_value() || *next_verb == PathVerb::Move || *next_verb == PathVerb::Close;
    if (is_end) {
        Point last = points[count - 1];
        size_t offset = count - 1;
        size_t controls = count - 1;
        Point tangent = Point::zero();
        for (;;) {
            offset -= 1;
            tangent = last - points[offset];
            if (!tangent.is_zero()) break;
            controls -= 1;
            if (controls == 0) break;
        }
        if (tangent.is_zero()) {
            tangent = Point::from_xy(-1.0f, 0.0f);
            controls = count - 1;
        } else {
            tangent.normalize();
        }
        offset = count - 1;
        for (;;) {
            points[offset].x += tangent.x * cap_outset;
            points[offset].y += tangent.y * cap_outset;
            if (offset == 0) break;
            offset -= 1;
            controls += 1;
            if (controls >= count) break;
        }
    }
}

static std::optional<Rect> compute_nocheck_quad_bounds(const Point points[3]) {
    assert(points[0].is_finite());
    assert(points[1].is_finite());
    assert(points[2].is_finite());
    auto minv = points[0].to_f32x2();
    auto maxv = minv;
    for (int i = 1; i < 3; ++i) {
        auto p = points[i].to_f32x2();
        minv = minv.min(p);
        maxv = maxv.max(p);
    }
    return Rect::from_ltrb(minv.x(), minv.y(), maxv.x(), maxv.y());
}

static uint32_t compute_int_quad_dist(const Point points[3]) {
    float dx = std::abs(half_f32(points[0].x + points[2].x) - points[1].x);
    float dy = std::abs(half_f32(points[0].y + points[2].y) - points[1].y);
    int32_t ix = saturate_cast_i32_from_f32(std::ceil(dx));
    int32_t iy = saturate_cast_i32_from_f32(std::ceil(dy));
    uint32_t ux = static_cast<uint32_t>(std::max(0, ix));
    uint32_t uy = static_cast<uint32_t>(std::max(0, iy));
    return (ux > uy) ? (ux + (uy >> 1)) : (uy + (ux >> 1));
}

static uint8_t compute_quad_level(const Point points[3]) {
    uint32_t d = compute_int_quad_dist(points);
    uint32_t lz = (d == 0) ? 32u : static_cast<uint32_t>(std::countl_zero(d));
    uint32_t level = (33u - lz) >> 1;
    if (level > MAX_QUAD_SUBDIVIDE_LEVEL) level = MAX_QUAD_SUBDIVIDE_LEVEL;
    return static_cast<uint8_t>(level);
}

static void hair_quad2(const Point points[3], const ScreenIntRect* clip, uint8_t level, LineProc line_proc, Blitter* blitter) {
    assert(level <= MAX_QUAD_SUBDIVIDE_LEVEL);
    auto coeff = tiny_skia_path::path_geometry::QuadCoeff::from_points(points);

    constexpr size_t MAX_POINTS = (1u << MAX_QUAD_SUBDIVIDE_LEVEL) + 1;
    size_t lines = 1u << level;
    assert(lines < MAX_POINTS);

    Point tmp[MAX_POINTS];
    tmp[0] = points[0];

    auto t = tiny_skia_path::f32x2();
    auto dt = tiny_skia_path::f32x2::splat(1.0f / static_cast<float>(lines));
    for (size_t i = 1; i < lines; ++i) {
        t = t + dt;
        auto v = (coeff.a * t + coeff.b) * t + coeff.c;
        tmp[i] = Point::from_xy(v.x(), v.y());
    }

    tmp[lines] = points[2];
    line_proc(tmp, lines + 1, clip, blitter);
}

static void hair_quad(const Point points[3], const ScreenIntRect* clip, const IntRect* inset_clip, const IntRect* outset_clip,
                      uint8_t level, LineProc line_proc, Blitter* blitter) {
    const ScreenIntRect* clip2 = clip;
    if (inset_clip) {
        assert(outset_clip);
        auto inset_r = inset_clip->to_rect();
        auto outset_r = outset_clip->to_rect();
        auto bounds = compute_nocheck_quad_bounds(points);
        if (!bounds) return;
        if (!geometric_overlap(outset_r, *bounds)) return;
        if (geometric_contains(inset_r, *bounds)) clip2 = nullptr;
    }
    hair_quad2(points, clip2, level, line_proc, blitter);
}

static std::optional<Rect> compute_nocheck_cubic_bounds(const Point points[4]) {
    assert(points[0].is_finite());
    assert(points[1].is_finite());
    assert(points[2].is_finite());
    assert(points[3].is_finite());
    auto minv = points[0].to_f32x2();
    auto maxv = minv;
    for (int i = 1; i < 4; ++i) {
        auto p = points[i].to_f32x2();
        minv = minv.min(p);
        maxv = maxv.max(p);
    }
    return Rect::from_ltrb(minv.x(), minv.y(), maxv.x(), maxv.y());
}

static bool lt_90(Point p0, Point pivot, Point p2) { return (p0 - pivot).dot(p2 - pivot) >= 0.0f; }

static bool quick_cubic_niceness_check(const Point points[4]) {
    return lt_90(points[1], points[0], points[3]) && lt_90(points[2], points[0], points[3]) &&
           lt_90(points[1], points[3], points[0]) && lt_90(points[2], points[3], points[0]);
}

static size_t compute_cubic_segments(const Point points[4]) {
    auto p0 = points[0].to_f32x2();
    auto p1 = points[1].to_f32x2();
    auto p2 = points[2].to_f32x2();
    auto p3 = points[3].to_f32x2();

    auto one_third = tiny_skia_path::f32x2::splat(1.0f / 3.0f);
    auto two_third = tiny_skia_path::f32x2::splat(2.0f / 3.0f);

    auto p13 = one_third * p3 + two_third * p0;
    auto p23 = one_third * p0 + two_third * p3;

    auto diff = (p1 - p13).abs().max((p2 - p23).abs()).max_component();
    float tol = 1.0f / 8.0f;

    for (uint8_t i = 0; i < MAX_CUBIC_SUBDIVIDE_LEVEL; ++i) {
        if (diff < tol) return 1u << i;
        tol *= 4.0f;
    }
    return 1u << MAX_CUBIC_SUBDIVIDE_LEVEL;
}

static void hair_cubic2(const Point points[4], const ScreenIntRect* clip, LineProc line_proc, Blitter* blitter) {
    size_t lines = compute_cubic_segments(points);
    assert(lines > 0);
    if (lines == 1) {
        Point seg[2] = {points[0], points[3]};
        line_proc(seg, 2, clip, blitter);
        return;
    }

    auto coeff = tiny_skia_path::path_geometry::CubicCoeff::from_points(points);

    constexpr size_t MAX_POINTS = (1u << MAX_CUBIC_SUBDIVIDE_LEVEL) + 1;
    assert(lines < MAX_POINTS);
    Point tmp[MAX_POINTS];

    auto dt = tiny_skia_path::f32x2::splat(1.0f / static_cast<float>(lines));
    auto t = tiny_skia_path::f32x2();

    tmp[0] = points[0];
    for (size_t i = 1; i < lines; ++i) {
        t = t + dt;
        tmp[i] = Point::from_f32x2(((coeff.a * t + coeff.b) * t + coeff.c) * t + coeff.d);
    }

    bool all_finite = true;
    for (size_t i = 0; i < lines; ++i) { if (!tmp[i].is_finite()) { all_finite = false; break; } }
    if (all_finite) {
        tmp[lines] = points[3];
        line_proc(tmp, lines + 1, clip, blitter);
    }
}

static void hair_cubic(const Point points[4], const ScreenIntRect* clip, const IntRect* inset_clip, const IntRect* outset_clip,
                       LineProc line_proc, Blitter* blitter) {
    const ScreenIntRect* clip2 = clip;
    if (inset_clip) {
        assert(outset_clip);
        auto inset_r = inset_clip->to_rect();
        auto outset_r = outset_clip->to_rect();
        auto bounds = compute_nocheck_cubic_bounds(points);
        if (!bounds) return;
        if (!geometric_overlap(outset_r, *bounds)) return;
        if (geometric_contains(inset_r, *bounds)) clip2 = nullptr;
    }

    if (quick_cubic_niceness_check(points)) {
        hair_cubic2(points, clip2, line_proc, blitter);
    } else {
        Point tmp[13];
        for (int i = 0; i < 13; ++i) tmp[i] = Point::zero();
        tiny_skia_path::NormalizedF32Exclusive t_values[3] = {
            tiny_skia_path::NormalizedF32Exclusive::ANY(),
            tiny_skia_path::NormalizedF32Exclusive::ANY(),
            tiny_skia_path::NormalizedF32Exclusive::ANY()};
        // tiny-skia path_geometry::chop_cubic_at_max_curvature
        size_t count = tiny_skia::path_geometry::chop_cubic_at_max_curvature(points, t_values, tmp);
        for (size_t i = 0; i < count; ++i) {
            size_t offset = i * 3;
            Point new_points[4] = {tmp[offset], tmp[offset + 1], tmp[offset + 2], tmp[offset + 3]};
            hair_cubic2(new_points, clip2, line_proc, blitter);
        }
    }
}

void stroke_path_impl(const Path& path, LineCap line_cap, const ScreenIntRect& clip, LineProc line_proc, Blitter* blitter) {
    std::optional<IntRect> inset_clip;
    std::optional<IntRect> outset_clip;

    {
        float cap_out = (line_cap == LineCap::Butt) ? 1.0f : 2.0f;
        auto ib_opt = path.bounds().outset(cap_out, cap_out);
        if (!ib_opt) return;
        auto ib = ib_opt->round_out();
        if (!ib) return;
        auto clip_ir = clip.to_int_rect();
        if (!clip_ir.intersect(*ib)) return;

        if (!clip_ir.contains(*ib)) {
            auto out_r = clip_ir.make_outset(1, 1);
            if (!out_r) return;
            outset_clip = *out_r;
            auto in_r = clip_ir.inset(1, 1);
            if (!in_r) return;
            inset_clip = *in_r;
        }
    }

    const ScreenIntRect* clip_ptr = &clip;
    PathVerb prev_verb = PathVerb::Move;
    Point first_pt = Point::zero();
    Point last_pt = Point::zero();

    auto iter = path.segments();
    while (auto segment = iter.next()) {
        PathVerb verb = iter.curr_verb();
        std::optional<PathVerb> next_verb = iter.next_verb();
        Point last_pt2 = Point::zero();

        if (segment->kind == PathSegment::Kind::MoveTo) {
            first_pt = segment->p1;
            last_pt = segment->p1;
            last_pt2 = segment->p1;
        } else if (segment->kind == PathSegment::Kind::LineTo) {
            Point pts[2] = {last_pt, segment->p1};
            if (line_cap != LineCap::Butt) {
                extend_pts(line_cap, prev_verb, next_verb, pts, 2);
            }
            line_proc(pts, 2, clip_ptr, blitter);
            last_pt = segment->p1;
            last_pt2 = pts[0];
        } else if (segment->kind == PathSegment::Kind::QuadTo) {
            Point pts[3] = {last_pt, segment->p1, segment->p2};
            if (line_cap != LineCap::Butt) {
                extend_pts(line_cap, prev_verb, next_verb, pts, 3);
            }
            hair_quad(pts, clip_ptr,
                      inset_clip ? &*inset_clip : nullptr,
                      outset_clip ? &*outset_clip : nullptr,
                      compute_quad_level(pts), line_proc, blitter);
            last_pt = segment->p2;
            last_pt2 = pts[0];
        } else if (segment->kind == PathSegment::Kind::CubicTo) {
            Point pts[4] = {last_pt, segment->p1, segment->p2, segment->p3};
            if (line_cap != LineCap::Butt) {
                extend_pts(line_cap, prev_verb, next_verb, pts, 4);
            }
            hair_cubic(pts, clip_ptr,
                       inset_clip ? &*inset_clip : nullptr,
                       outset_clip ? &*outset_clip : nullptr,
                       line_proc, blitter);
            last_pt = segment->p3;
            last_pt2 = pts[0];
        } else if (segment->kind == PathSegment::Kind::Close) {
            Point pts[2] = {last_pt, first_pt};
            if (line_cap != LineCap::Butt && prev_verb == PathVerb::Move) {
                extend_pts(line_cap, prev_verb, next_verb, pts, 2);
            }
            line_proc(pts, 2, clip_ptr, blitter);
            last_pt2 = pts[0];
        }

        if (line_cap != LineCap::Butt) {
            if (prev_verb == PathVerb::Move &&
                (verb == PathVerb::Line || verb == PathVerb::Quad || verb == PathVerb::Cubic)) {
                first_pt = last_pt2;
            }
            prev_verb = verb;
        }
    }
}

void stroke_path(const Path& path, LineCap line_cap, const ScreenIntRect& clip, Blitter* blitter) {
    stroke_path_impl(path, line_cap, clip, hair_line_rgn, blitter);
}

} // namespace tiny_skia::scan::hairline


