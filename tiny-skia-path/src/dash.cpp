#include "dash.hpp"
#include "path.hpp"
#include "path_builder.hpp"
#include "path_geometry.hpp"
#include "scalar.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>

namespace tiny_skia_path {

static float adjust_dash_offset(float offset, float len) {
    if (offset < 0.0f) {
        offset = -offset;
        if (offset > len) offset = std::fmod(offset, len);
        offset = len - offset;
        assert(offset <= len);
        if (offset == len) offset = 0.0f;
        return offset;
    } else if (offset >= len) {
        return std::fmod(offset, len);
    } else {
        return offset;
    }
}

static std::pair<float, size_t> find_first_interval(const std::vector<float>& dash_array, float dash_offset) {
    for (size_t i = 0; i < dash_array.size(); ++i) {
        float gap = dash_array[i];
        if (dash_offset > gap || (dash_offset == gap && gap != 0.0f)) {
            dash_offset -= gap;
        } else {
            return {gap - dash_offset, i};
        }
    }
    return {dash_array[0], 0};
}

std::optional<StrokeDash> StrokeDash::new_(std::vector<float> dash_array, float dash_offset) {
    auto fo = FiniteF32::new_(dash_offset);
    if (!fo) return std::nullopt;
    if (dash_array.size() < 2 || dash_array.size() % 2 != 0) return std::nullopt;
    for (float n : dash_array) if (n < 0.0f) return std::nullopt;
    float sum = 0.0f;
    for (float n : dash_array) sum += n;
    auto interval_len_opt = NonZeroPositiveF32::new_(sum);
    if (!interval_len_opt) return std::nullopt;
    float adj = adjust_dash_offset(fo->get(), interval_len_opt->get());
    auto [first_len, first_index] = find_first_interval(dash_array, adj);
    StrokeDash d;
    d.array = std::move(dash_array);
    d.offset = adj;
    d.interval_len = *interval_len_opt;
    d.first_len = first_len;
    d.first_index = first_index;
    return d;
}

static constexpr uint32_t MAX_T_VALUE = 0x3FFFFFFF;

enum class SegmentType { Line, Quad, Cubic };

struct Segment {
    float distance = 0.0f;
    size_t point_index = 0;
    uint32_t t_value = 0;
    SegmentType kind = SegmentType::Line;

    float scalar_t() const {
        assert(t_value <= MAX_T_VALUE);
        const float MAX_T_RECIPROCAL = 1.0f / (float)MAX_T_VALUE;
        return (float)t_value * MAX_T_RECIPROCAL;
    }
};

static uint32_t t_span_big_enough(uint32_t t_span) { assert(t_span <= MAX_T_VALUE); return t_span >> 10; }
static float interp(float a, float b, NormalizedF32 t) { return a + (b - a) * t.get(); }
static float interp_safe(float a, float b, float t) { assert(t >= 0.0f && t <= 1.0f); return a + (b - a) * t; }

static bool quad_too_curvy(Point p0, Point p1, Point p2, float tolerance) {
    float dx = scalar::half(p1.x) - scalar::half(scalar::half(p0.x + p2.x));
    float dy = scalar::half(p1.y) - scalar::half(scalar::half(p0.y + p2.y));
    float dist = std::max(std::fabs(dx), std::fabs(dy));
    return dist > tolerance;
}

static bool cheap_dist_exceeds_limit(Point pt, float x, float y, float tolerance) {
    float dist = std::max(std::fabs(x - pt.x), std::fabs(y - pt.y));
    return dist > tolerance;
}

static bool cubic_too_curvy(Point p0, Point p1, Point p2, Point p3, float tolerance) {
    bool n0 = cheap_dist_exceeds_limit(p1, interp_safe(p0.x, p3.x, 1.0f / 3.0f), interp_safe(p0.y, p3.y, 1.0f / 3.0f), tolerance);
    bool n1 = cheap_dist_exceeds_limit(p2, interp_safe(p0.x, p3.x, 2.0f / 3.0f), interp_safe(p0.y, p3.y, 2.0f / 3.0f), tolerance);
    return n0 || n1;
}

struct ContourMeasure {
    std::vector<Segment> segments;
    std::vector<Point> points;
    float length = 0.0f;
    bool is_closed = false;

    float compute_line_seg(Point p0, Point p1, float distance, size_t point_index);
    float compute_quad_segs(Point p0, Point p1, Point p2, float distance, uint32_t min_t, uint32_t max_t, size_t point_index, float tolerance);
    float compute_cubic_segs(Point p0, Point p1, Point p2, Point p3, float distance, uint32_t min_t, uint32_t max_t, size_t point_index, float tolerance);
    std::optional<std::pair<size_t, NormalizedF32>> distance_to_segment(float distance) const;
    void push_segment(float start_d, float stop_d, bool start_with_move_to, PathBuilder& pb) const;
};

static int32_t find_segment(const std::vector<Segment>& base, float key) {
    uint32_t lo = 0;
    uint32_t hi = (uint32_t)(base.size() - 1);
    while (lo < hi) {
        uint32_t mid = (hi + lo) >> 1;
        if (base[mid].distance < key) lo = mid + 1;
        else hi = mid;
    }
    if (base[hi].distance < key) { hi += 1; hi = ~hi; }
    else if (key < base[hi].distance) { hi = ~hi; }
    return (int32_t)hi;
}

float ContourMeasure::compute_line_seg(Point p0, Point p1, float distance, size_t point_index) {
    float d = p0.distance(p1);
    assert(d >= 0.0f);
    float prev_d = distance;
    distance += d;
    if (distance > prev_d) {
        assert(point_index < points.size());
        segments.push_back(Segment{distance, point_index, MAX_T_VALUE, SegmentType::Line});
    }
    return distance;
}

float ContourMeasure::compute_quad_segs(Point p0, Point p1, Point p2, float distance, uint32_t min_t, uint32_t max_t, size_t point_index, float tolerance) {
    if (t_span_big_enough(max_t - min_t) != 0 && quad_too_curvy(p0, p1, p2, tolerance)) {
        Point tmp[5] = {};
        uint32_t half_t = (min_t + max_t) >> 1;
        Point src[3] = {p0,p1,p2};
        path_geometry::chop_quad_at(src, NormalizedF32Exclusive::HALF(), tmp);
        distance = compute_quad_segs(tmp[0],tmp[1],tmp[2],distance,min_t,half_t,point_index,tolerance);
        distance = compute_quad_segs(tmp[2],tmp[3],tmp[4],distance,half_t,max_t,point_index,tolerance);
    } else {
        float d = p0.distance(p2);
        float prev_d = distance;
        distance += d;
        if (distance > prev_d) {
            assert(point_index < points.size());
            segments.push_back(Segment{distance, point_index, max_t, SegmentType::Quad});
        }
    }
    return distance;
}

float ContourMeasure::compute_cubic_segs(Point p0, Point p1, Point p2, Point p3, float distance, uint32_t min_t, uint32_t max_t, size_t point_index, float tolerance) {
    if (t_span_big_enough(max_t - min_t) != 0 && cubic_too_curvy(p0,p1,p2,p3,tolerance)) {
        Point tmp[7] = {};
        uint32_t half_t = (min_t + max_t) >> 1;
        Point src[4] = {p0,p1,p2,p3};
        path_geometry::chop_cubic_at2(src, NormalizedF32Exclusive::HALF(), tmp);
        distance = compute_cubic_segs(tmp[0],tmp[1],tmp[2],tmp[3],distance,min_t,half_t,point_index,tolerance);
        distance = compute_cubic_segs(tmp[3],tmp[4],tmp[5],tmp[6],distance,half_t,max_t,point_index,tolerance);
    } else {
        float d = p0.distance(p3);
        float prev_d = distance;
        distance += d;
        if (distance > prev_d) {
            assert(point_index < points.size());
            segments.push_back(Segment{distance, point_index, max_t, SegmentType::Cubic});
        }
    }
    return distance;
}

static void compute_pos_tan(const Point* points, SegmentType seg_kind, NormalizedF32 t, Point* pos, Point* tangent) {
    switch (seg_kind) {
        case SegmentType::Line:
            if (pos) *pos = Point::from_xy(interp(points[0].x, points[1].x, t), interp(points[0].y, points[1].y, t));
            if (tangent) tangent->set_normalize(points[1].x - points[0].x, points[1].y - points[0].y);
            break;
        case SegmentType::Quad: {
            Point src[3] = {points[0], points[1], points[2]};
            if (pos) *pos = path_geometry::eval_quad_at(src, t);
            if (tangent) { *tangent = path_geometry::eval_quad_tangent_at(src, t); tangent->normalize(); }
            break;
        }
        case SegmentType::Cubic: {
            Point src[4] = {points[0], points[1], points[2], points[3]};
            if (pos) *pos = path_geometry::eval_cubic_pos_at(src, t);
            if (tangent) { *tangent = path_geometry::eval_cubic_tangent_at(src, t); tangent->normalize(); }
            break;
        }
    }
}

static void segment_to(const Point* points, SegmentType seg_kind, NormalizedF32 start_t, NormalizedF32 stop_t, PathBuilder& pb) {
    assert(start_t.get() <= stop_t.get());
    if (start_t == stop_t) {
        if (auto pt = pb.last_point()) pb.line_to(pt->x, pt->y);
        return;
    }
    switch (seg_kind) {
        case SegmentType::Line:
            if (stop_t.get() == 1.0f) pb.line_to(points[1].x, points[1].y);
            else pb.line_to(interp(points[0].x, points[1].x, stop_t), interp(points[0].y, points[1].y, stop_t));
            break;
        case SegmentType::Quad: {
            Point tmp0[5] = {}; Point tmp1[5] = {};
            Point src[3] = {points[0], points[1], points[2]};
            if (start_t.get() == 0.0f) {
                if (stop_t.get() == 1.0f) pb.quad_to_pt(points[1], points[2]);
                else { auto st = NormalizedF32Exclusive::new_bounded(stop_t.get()); path_geometry::chop_quad_at(src, st, tmp0); pb.quad_to_pt(tmp0[1], tmp0[2]); }
            } else {
                auto start_tt = NormalizedF32Exclusive::new_bounded(start_t.get());
                path_geometry::chop_quad_at(src, start_tt, tmp0);
                if (stop_t.get() == 1.0f) pb.quad_to_pt(tmp0[3], tmp0[4]);
                else {
                    float new_t = (stop_t.get() - start_t.get()) / (1.0f - start_t.get());
                    auto nt = NormalizedF32Exclusive::new_bounded(new_t);
                    Point src2[3] = {tmp0[2], tmp0[3], tmp0[4]};
                    path_geometry::chop_quad_at(src2, nt, tmp1);
                    pb.quad_to_pt(tmp1[1], tmp1[2]);
                }
            }
            break;
        }
        case SegmentType::Cubic: {
            Point tmp0[7] = {}; Point tmp1[7] = {};
            Point src[4] = {points[0], points[1], points[2], points[3]};
            if (start_t.get() == 0.0f) {
                if (stop_t.get() == 1.0f) pb.cubic_to_pt(points[1], points[2], points[3]);
                else { auto st = NormalizedF32Exclusive::new_bounded(stop_t.get()); path_geometry::chop_cubic_at2(src, st, tmp0); pb.cubic_to_pt(tmp0[1], tmp0[2], tmp0[3]); }
            } else {
                auto start_tt = NormalizedF32Exclusive::new_bounded(start_t.get());
                path_geometry::chop_cubic_at2(src, start_tt, tmp0);
                if (stop_t.get() == 1.0f) pb.cubic_to_pt(tmp0[4], tmp0[5], tmp0[6]);
                else {
                    float new_t = (stop_t.get() - start_t.get()) / (1.0f - start_t.get());
                    auto nt = NormalizedF32Exclusive::new_bounded(new_t);
                    Point src2[4] = {tmp0[3], tmp0[4], tmp0[5], tmp0[6]};
                    path_geometry::chop_cubic_at2(src2, nt, tmp1);
                    pb.cubic_to_pt(tmp1[1], tmp1[2], tmp1[3]);
                }
            }
            break;
        }
    }
}

std::optional<std::pair<size_t, NormalizedF32>> ContourMeasure::distance_to_segment(float distance) const {
    assert(distance >= 0.0f && distance <= length);
    int32_t index = find_segment(segments, distance);
    index ^= index >> 31;
    size_t idx = (size_t)index;
    Segment seg = segments[idx];
    float start_t = 0.0f;
    float start_d = 0.0f;
    if (idx > 0) {
        start_d = segments[idx - 1].distance;
        if (segments[idx - 1].point_index == seg.point_index) {
            assert(segments[idx - 1].kind == seg.kind);
            start_t = segments[idx - 1].scalar_t();
        }
    }
    assert(seg.scalar_t() > start_t);
    assert(distance >= start_d);
    assert(seg.distance > start_d);
    float t = start_t + (seg.scalar_t() - start_t) * (distance - start_d) / (seg.distance - start_d);
    auto nt = NormalizedF32::new_(t);
    if (!nt) return std::nullopt;
    return std::pair<size_t, NormalizedF32>{idx, *nt};
}

void ContourMeasure::push_segment(float start_d, float stop_d, bool start_with_move_to, PathBuilder& pb) const {
    if (start_d < 0.0f) start_d = 0.0f;
    if (stop_d > length) stop_d = length;
    if (!(start_d <= stop_d)) return;
    if (segments.empty()) return;
    auto s0 = distance_to_segment(start_d);
    if (!s0) return;
    auto [seg_index, start_t] = *s0;
    Segment seg = segments[seg_index];
    auto s1 = distance_to_segment(stop_d);
    if (!s1) return;
    auto [stop_seg_index, stop_t] = *s1;
    Segment stop_seg = segments[stop_seg_index];
    Point p = Point::zero();
    if (start_with_move_to) {
        compute_pos_tan(&points[seg.point_index], seg.kind, start_t, &p, nullptr);
        pb.move_to(p.x, p.y);
    }
    if (seg.point_index == stop_seg.point_index) {
        segment_to(&points[seg.point_index], seg.kind, start_t, stop_t, pb);
    } else {
        size_t new_seg_index = seg_index;
        do {
            segment_to(&points[seg.point_index], seg.kind, start_t, *NormalizedF32::new_(1.0f), pb);
            size_t old_point_index = seg.point_index;
            do { new_seg_index += 1; } while (segments[new_seg_index].point_index == old_point_index);
            seg = segments[new_seg_index];
            start_t = *NormalizedF32::new_(0.0f);
        } while (seg.point_index < stop_seg.point_index);
        segment_to(&points[seg.point_index], seg.kind, *NormalizedF32::new_(0.0f), stop_t, pb);
    }
}

static std::optional<Path> dash_impl(const Path& src, const StrokeDash& dash, float res_scale) {
    auto is_even = [](size_t x){ return x % 2 == 0; };
    PathBuilder pb;
    float dash_count = 0.0f;
    // ContourMeasureIter
    PathSegmentsIter iter = src.segments();
    const float CHEAP_DIST_LIMIT = 0.5f;
    float tolerance = CHEAP_DIST_LIMIT * scalar::invert(res_scale);

    // iterate contours
    while (true) {
        // build next contour
        ContourMeasure contour;
        size_t point_index = 0;
        float distance = 0.0f;
        bool have_seen_close = false;
        Point prev_p = Point::zero();
        bool got_any = false;
        while (auto seg = iter.next()) {
            got_any = true;
            switch (seg->kind) {
                case PathSegment::Kind::MoveTo:
                    contour.points.push_back(seg->p1);
                    prev_p = seg->p1;
                    break;
                case PathSegment::Kind::LineTo: {
                    float prev_d = distance;
                    distance = contour.compute_line_seg(prev_p, seg->p1, distance, point_index);
                    if (distance > prev_d) { contour.points.push_back(seg->p1); point_index += 1; }
                    prev_p = seg->p1; break;
                }
                case PathSegment::Kind::QuadTo: {
                    float prev_d = distance;
                    distance = contour.compute_quad_segs(prev_p, seg->p1, seg->p2, distance, 0, MAX_T_VALUE, point_index, tolerance);
                    if (distance > prev_d) { contour.points.push_back(seg->p1); contour.points.push_back(seg->p2); point_index += 2; }
                    prev_p = seg->p2; break;
                }
                case PathSegment::Kind::CubicTo: {
                    float prev_d = distance;
                    distance = contour.compute_cubic_segs(prev_p, seg->p1, seg->p2, seg->p3, distance, 0, MAX_T_VALUE, point_index, tolerance);
                    if (distance > prev_d) { contour.points.push_back(seg->p1); contour.points.push_back(seg->p2); contour.points.push_back(seg->p3); point_index += 3; }
                    prev_p = seg->p3; break;
                }
                case PathSegment::Kind::Close:
                    have_seen_close = true; break;
            }
            if (iter.next_verb() == PathVerb::Move) break;
        }
        if (!got_any) break;
        if (!std::isfinite(distance)) return std::nullopt;
        if (have_seen_close) {
            float prev_d = distance;
            Point first_pt = contour.points[0];
            distance = contour.compute_line_seg(contour.points[point_index], first_pt, distance, point_index);
            if (distance > prev_d) contour.points.push_back(first_pt);
        }
        contour.length = distance;
        contour.is_closed = have_seen_close;
        if (contour.points.empty()) continue;

        // dash the contour
        bool skip_first_segment = contour.is_closed;
        bool added_segment = false;
        size_t index = dash.first_index;
        const size_t MAX_DASH_COUNT = 1000000;
        dash_count += contour.length * (float)(dash.array.size() >> 1) / dash.interval_len.get();
        if (dash_count > (float)MAX_DASH_COUNT) return std::nullopt;
        float dist = 0.0f;
        float d_len = dash.first_len;
        while (dist < contour.length) {
            added_segment = false;
            if (is_even(index) && !skip_first_segment) {
                added_segment = true;
                contour.push_segment(dist, dist + d_len, true, pb);
            }
            dist += d_len;
            skip_first_segment = false;
            index += 1;
            if (index == dash.array.size()) index = 0;
            d_len = dash.array[index];
        }
        if (contour.is_closed && is_even(dash.first_index) && dash.first_len >= 0.0f) {
            contour.push_segment(0.0f, dash.first_len, !added_segment, pb);
        }
    }
    return std::move(pb).finish();
}

std::optional<Path> Path::dash(const StrokeDash& dash, float resolution_scale) const {
    return dash_impl(*this, dash, resolution_scale);
}

} // namespace tiny_skia_path
