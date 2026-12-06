#include "stroker.hpp"
#include "path.hpp"
#include "path_builder.hpp"
#include "transform.hpp"
#include "path_geometry.hpp"
#include "scalar.hpp"
#include <algorithm>
#include <cmath>
#include <cassert>

namespace tiny_skia_path {

bool fn_ptr_eq(CapProc f1, CapProc f2) { return f1 == f2; }

bool set_normal_unit_normal(Point before, Point after, float scale, float radius, Point* normal, Point* unit_normal) {
    if (!unit_normal->set_normalize((after.x - before.x) * scale, (after.y - before.y) * scale)) return false;
    unit_normal->rotate_ccw();
    *normal = unit_normal->scaled(radius);
    return true;
}

bool set_normal_unit_normal2(Point vec, float radius, Point* normal, Point* unit_normal) {
    if (!unit_normal->set_normalize(vec.x, vec.y)) return false;
    unit_normal->rotate_ccw();
    *normal = unit_normal->scaled(radius);
    return true;
}

void butt_capper(Point, Point, Point stop, const PathBuilder*, PathBuilder* path) {
    path->line_to(stop.x, stop.y);
}

void round_capper(Point pivot, Point normal, Point stop, const PathBuilder*, PathBuilder* path) {
    Point parallel = normal;
    parallel.rotate_cw();
    Point projected_center = pivot + parallel;
    path->conic_points_to(projected_center + normal, projected_center, SCALAR_ROOT_2_OVER_2);
    path->conic_points_to(projected_center - normal, stop, SCALAR_ROOT_2_OVER_2);
}

void square_capper(Point pivot, Point normal, Point stop, const PathBuilder* other_path, PathBuilder* path) {
    Point parallel = normal;
    parallel.rotate_cw();
    if (other_path != nullptr) {
        path->set_last_point(Point::from_xy(pivot.x + normal.x + parallel.x, pivot.y + normal.y + parallel.y));
        path->line_to(pivot.x - normal.x + parallel.x, pivot.y - normal.y + parallel.y);
    } else {
        path->line_to(pivot.x + normal.x + parallel.x, pivot.y + normal.y + parallel.y);
        path->line_to(pivot.x - normal.x + parallel.x, pivot.y - normal.y + parallel.y);
        path->line_to(stop.x, stop.y);
    }
}

CapProc cap_factory(LineCap cap) {
    switch (cap) {
        case LineCap::Butt: return butt_capper;
        case LineCap::Round: return round_capper;
        case LineCap::Square: return square_capper;
    }
    return butt_capper;
}

static bool is_clockwise(Point before, Point after) { return before.x * after.y > before.y * after.x; }

enum class AngleType { Nearly180, Sharp, Shallow, NearlyLine };

static AngleType dot_to_angle_type(float dot) {
    if (dot >= 0.0f) {
        if (scalar::is_nearly_zero(1.0f - dot)) return AngleType::NearlyLine;
        return AngleType::Shallow;
    } else {
        if (scalar::is_nearly_zero(1.0f + dot)) return AngleType::Nearly180;
        return AngleType::Sharp;
    }
}

static void handle_inner_join(Point pivot, Point after, PathBuilder* inner) {
    inner->line_to(pivot.x, pivot.y);
    inner->line_to(pivot.x - after.x, pivot.y - after.y);
}

void bevel_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float, bool, bool, SwappableBuilders builders) {
    Point after = after_unit_normal.scaled(radius);
    if (!is_clockwise(before_unit_normal, after_unit_normal)) {
        builders.swap();
        after = -after;
    }
    builders.outer->line_to(pivot.x + after.x, pivot.y + after.y);
    handle_inner_join(pivot, after, builders.inner);
}

void round_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float, bool, bool, SwappableBuilders builders) {
    float dot_prod = before_unit_normal.dot(after_unit_normal);
    AngleType angle_type = dot_to_angle_type(dot_prod);
    if (angle_type == AngleType::NearlyLine) return;
    Point before = before_unit_normal;
    Point after = after_unit_normal;
    PathDirection dir = PathDirection::CW;
    if (!is_clockwise(before, after)) {
        builders.swap();
        before = -before;
        after = -after;
        dir = PathDirection::CCW;
    }
    Transform ts = Transform::from_row(radius, 0.0f, 0.0f, radius, pivot.x, pivot.y);
    path_geometry::Conic conics[5];
    auto count = path_geometry::Conic::build_unit_arc(before, after, dir, ts, conics);
    if (count) {
        for (size_t i = 0; i < *count; ++i) {
            builders.outer->conic_points_to(conics[i].points[1], conics[i].points[2], conics[i].weight);
        }
        after.scale(radius);
        handle_inner_join(pivot, after, builders.inner);
    }
}

static void do_blunt_or_clipped(SwappableBuilders builders, Point pivot, float radius, bool prev_is_line, bool curr_is_line,
                                Point before, Point mid, Point after, float inv_miter_limit, bool miter_clip) {
    after.scale(radius);
    if (miter_clip) {
        mid.normalize();
        float cos_beta = before.dot(mid);
        float sin_beta = before.cross(mid);
        float x = (std::fabs(sin_beta) <= SCALAR_NEARLY_ZERO) ? (1.0f / inv_miter_limit) : (((1.0f / inv_miter_limit) - cos_beta) / sin_beta);
        before.scale(radius);
        Point before_tangent = before; before_tangent.rotate_cw();
        Point after_tangent = after; after_tangent.rotate_ccw();
        Point c1 = pivot + before + before_tangent.scaled(x);
        Point c2 = pivot + after + after_tangent.scaled(x);
        if (prev_is_line) builders.outer->set_last_point(c1);
        else builders.outer->line_to(c1.x, c1.y);
        builders.outer->line_to(c2.x, c2.y);
    }
    if (!curr_is_line) builders.outer->line_to(pivot.x + after.x, pivot.y + after.y);
    handle_inner_join(pivot, after, builders.inner);
}

static void do_miter(SwappableBuilders builders, Point pivot, float radius, bool prev_is_line, bool curr_is_line, Point mid, Point after) {
    after.scale(radius);
    if (prev_is_line) builders.outer->set_last_point(Point::from_xy(pivot.x + mid.x, pivot.y + mid.y));
    else builders.outer->line_to(pivot.x + mid.x, pivot.y + mid.y);
    if (!curr_is_line) builders.outer->line_to(pivot.x + after.x, pivot.y + after.y);
    handle_inner_join(pivot, after, builders.inner);
}

static void miter_joiner_inner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit,
                               bool miter_clip, bool prev_is_line, bool curr_is_line, SwappableBuilders builders) {
    float dot_prod = before_unit_normal.dot(after_unit_normal);
    AngleType angle_type = dot_to_angle_type(dot_prod);
    Point before = before_unit_normal;
    Point after = after_unit_normal;
    Point mid;
    if (angle_type == AngleType::NearlyLine) return;
    if (angle_type == AngleType::Nearly180) {
        curr_is_line = false;
        mid = (after - before).scaled(radius / 2.0f);
        do_blunt_or_clipped(builders, pivot, radius, prev_is_line, curr_is_line, before, mid, after, inv_miter_limit, miter_clip);
        return;
    }
    bool ccw = !is_clockwise(before, after);
    if (ccw) { builders.swap(); before = -before; after = -after; }
    if (dot_prod == 0.0f && inv_miter_limit <= SCALAR_ROOT_2_OVER_2) {
        mid = (before + after).scaled(radius);
        do_miter(builders, pivot, radius, prev_is_line, curr_is_line, mid, after);
        return;
    }
    if (angle_type == AngleType::Sharp) {
        mid = Point::from_xy(after.y - before.y, before.x - after.x);
        if (ccw) mid = -mid;
    } else {
        mid = Point::from_xy(before.x + after.x, before.y + after.y);
    }
    float sin_half_angle = std::sqrt(scalar::half(1.0f + dot_prod));
    if (sin_half_angle < inv_miter_limit) {
        curr_is_line = false;
        do_blunt_or_clipped(builders, pivot, radius, prev_is_line, curr_is_line, before, mid, after, inv_miter_limit, miter_clip);
        return;
    }
    mid.set_length(radius / sin_half_angle);
    do_miter(builders, pivot, radius, prev_is_line, curr_is_line, mid, after);
}

void miter_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders) {
    miter_joiner_inner(before_unit_normal, pivot, after_unit_normal, radius, inv_miter_limit, false, prev_is_line, curr_is_line, builders);
}

void miter_clip_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders) {
    miter_joiner_inner(before_unit_normal, pivot, after_unit_normal, radius, inv_miter_limit, true, prev_is_line, curr_is_line, builders);
}

JoinProc join_factory(LineJoin join) {
    switch (join) {
        case LineJoin::Miter: return miter_joiner;
        case LineJoin::MiterClip: return miter_clip_joiner;
        case LineJoin::Round: return round_joiner;
        case LineJoin::Bevel: return bevel_joiner;
    }
    return miter_joiner;
}

static bool degenerate_vector(Point v) { return !v.can_normalize(); }

static float pt_to_line(Point pt, Point line_start, Point line_end) {
    Point dxy = line_end - line_start;
    Point ab0 = pt - line_start;
    float numer = dxy.dot(ab0);
    float denom = dxy.dot(dxy);
    float t = numer / denom;
    if (t >= 0.0f && t <= 1.0f) {
        Point hit = Point::from_xy(line_start.x * (1.0f - t) + line_end.x * t, line_start.y * (1.0f - t) + line_end.y * t);
        return hit.distance_to_sqd(pt);
    }
    return pt.distance_to_sqd(line_start);
}

static bool quad_in_line(const Point quad[3]) {
    float pt_max = -1.0f;
    int outer1 = 0, outer2 = 0;
    for (int index = 0; index < 2; ++index) {
        for (int inner = index + 1; inner < 3; ++inner) {
            Point test_diff = quad[inner] - quad[index];
            float test_max = std::max(std::fabs(test_diff.x), std::fabs(test_diff.y));
            if (pt_max < test_max) { outer1 = index; outer2 = inner; pt_max = test_max; }
        }
    }
    assert(outer1 <= 1);
    assert(outer2 >= 1 && outer2 <= 2);
    assert(outer1 < outer2);
    int mid = outer1 ^ outer2 ^ 3;
    const float CURVATURE_SLOP = 0.000005f;
    float line_slop = pt_max * pt_max * CURVATURE_SLOP;
    return pt_to_line(quad[mid], quad[outer1], quad[outer2]) <= line_slop;
}

static std::pair<Point, ReductionType> check_quad_linear(const Point quad[3]) {
    bool degenerate_ab = degenerate_vector(quad[1] - quad[0]);
    bool degenerate_bc = degenerate_vector(quad[2] - quad[1]);
    if (degenerate_ab & degenerate_bc) return {Point::zero(), ReductionType::Point};
    if (degenerate_ab | degenerate_bc) return {Point::zero(), ReductionType::Line};
    if (!quad_in_line(quad)) return {Point::zero(), ReductionType::Quad};
    NormalizedF32 t = path_geometry::find_quad_max_curvature(quad);
    if (t.get() == 0.0f || t.get() == 1.0f) return {Point::zero(), ReductionType::Line};
    return {path_geometry::eval_quad_at(quad, t), ReductionType::Degenerate};
}

static size_t intersect_quad_ray(const Point line[2], const Point quad[3], NormalizedF32Exclusive roots[3]) {
    Point vec = line[1] - line[0];
    float r[3];
    for (int n = 0; n < 3; ++n) r[n] = (quad[n].y - line[0].y) * vec.x - (quad[n].x - line[0].x) * vec.y;
    float a = r[2];
    float b = r[1];
    float c = r[0];
    a += c - 2.0f * b;
    b -= c;
    return path_geometry::find_unit_quad_roots(a, 2.0f * b, c, roots);
}

static bool points_within_dist(Point near_pt, Point far_pt, float limit) {
    return near_pt.distance_to_sqd(far_pt) <= limit * limit;
}

static bool sharp_angle(const Point quad[3]) {
    Point smaller = quad[1] - quad[0];
    Point larger = quad[1] - quad[2];
    float smaller_len = smaller.length_sqd();
    float larger_len = larger.length_sqd();
    if (smaller_len > larger_len) { std::swap(smaller, larger); larger_len = smaller_len; }
    if (!smaller.set_length(larger_len)) return false;
    float dot = smaller.dot(larger);
    return dot > 0.0f;
}

static bool pt_in_quad_bounds(const Point quad[3], Point pt, float inv_res_scale) {
    float x_min = std::min({quad[0].x, quad[1].x, quad[2].x});
    if (pt.x + inv_res_scale < x_min) return false;
    float x_max = std::max({quad[0].x, quad[1].x, quad[2].x});
    if (pt.x - inv_res_scale > x_max) return false;
    float y_min = std::min({quad[0].y, quad[1].y, quad[2].y});
    if (pt.y + inv_res_scale < y_min) return false;
    float y_max = std::max({quad[0].y, quad[1].y, quad[2].y});
    if (pt.y - inv_res_scale > y_max) return false;
    return true;
}

bool QuadConstruct::init(NormalizedF32 start, NormalizedF32 end) {
    start_t = start;
    mid_t = *NormalizedF32::new_(scalar::half(start.get() + end.get()));
    end_t = end;
    start_set = false;
    end_set = false;
    return start_t.get() < mid_t.get() && mid_t.get() < end_t.get();
}

bool QuadConstruct::init_with_start(const QuadConstruct& parent) {
    if (!init(parent.start_t, parent.mid_t)) return false;
    quad[0] = parent.quad[0];
    tangent_start = parent.tangent_start;
    start_set = true;
    return true;
}

bool QuadConstruct::init_with_end(const QuadConstruct& parent) {
    if (!init(parent.mid_t, parent.end_t)) return false;
    quad[2] = parent.quad[2];
    tangent_end = parent.tangent_end;
    end_set = true;
    return true;
}

PathStroker PathStroker::new_() { return PathStroker{}; }

float PathStroker::compute_resolution_scale(const Transform& ts) {
    float sx = Point::from_xy(ts.sx, ts.kx).length();
    float sy = Point::from_xy(ts.ky, ts.sy).length();
    if (std::isfinite(sx) && std::isfinite(sy)) {
        float scale = std::max(sx, sy);
        if (scale > 0.0f) return scale;
    }
    return 1.0f;
}

bool PathStroker::is_current_contour_empty() const {
    return inner.is_zero_length_since_point(0) && outer.is_zero_length_since_point(first_outer_pt_index_in_contour);
}

std::optional<Path> PathStroker::stroke(const Path& path, const Stroke& stroke, float resolution_scale) {
    auto width = NonZeroPositiveF32::new_(stroke.width);
    if (!width) return std::nullopt;
    return stroke_inner(path, *width, stroke.miter_limit, stroke.line_cap, stroke.line_join, resolution_scale);
}

std::optional<Path> PathStroker::stroke_inner(const Path& path, NonZeroPositiveF32 width, float miter_limit, LineCap line_cap, LineJoin line_join, float res_scale) {
    float inv_miter_limit = 0.0f;
    if (line_join == LineJoin::Miter) {
        if (miter_limit <= 1.0f) line_join = LineJoin::Bevel;
        else inv_miter_limit = scalar::invert(miter_limit);
    }
    if (line_join == LineJoin::MiterClip) inv_miter_limit = scalar::invert(miter_limit);

    this->res_scale = res_scale;
    this->inv_res_scale = scalar::invert(res_scale * 4.0f);
    this->inv_res_scale_squared = scalar::sqr(this->inv_res_scale);
    this->radius = scalar::half(width.get());
    this->inv_miter_limit = inv_miter_limit;

    first_normal = Point::zero(); prev_normal = Point::zero();
    first_unit_normal = Point::zero(); prev_unit_normal = Point::zero();
    first_pt = Point::zero(); prev_pt = Point::zero();
    first_outer_pt = Point::zero();
    first_outer_pt_index_in_contour = 0;
    segment_count = -1;
    prev_is_line = false;
    capper = cap_factory(line_cap);
    joiner = join_factory(line_join);

    inner.clear(); inner.reserve(path.verbs_.size(), path.points_.size());
    outer.clear(); outer.reserve(path.verbs_.size() * 3, path.points_.size() * 3);
    cusper.clear();
    stroke_type = StrokeType::Outer;
    recursion_depth = 0; found_tangents = false; join_completed = false;

    bool last_segment_is_line = false;
    auto iter = path.segments();
    iter.set_auto_close(true);
    while (auto segment = iter.next()) {
        switch (segment->kind) {
            case PathSegment::Kind::MoveTo: move_to(segment->p1); break;
            case PathSegment::Kind::LineTo: line_to(segment->p1, &iter); last_segment_is_line = true; break;
            case PathSegment::Kind::QuadTo: quad_to(segment->p1, segment->p2); last_segment_is_line = false; break;
            case PathSegment::Kind::CubicTo: cubic_to(segment->p1, segment->p2, segment->p3); last_segment_is_line = false; break;
            case PathSegment::Kind::Close:
                if (line_cap != LineCap::Butt) {
                    if (has_only_move_to()) { line_to(move_to_pt(), nullptr); last_segment_is_line = true; continue; }
                    if (is_current_contour_empty()) { last_segment_is_line = true; continue; }
                }
                close(last_segment_is_line);
                break;
        }
    }
    return finish(last_segment_is_line);
}

void PathStroker::move_to(Point p) {
    if (segment_count > 0) finish_contour(false, false);
    segment_count = 0;
    first_pt = p; prev_pt = p; join_completed = false;
}

bool PathStroker::pre_join_to(Point p, bool curr_is_line, Point* normal, Point* unit_normal) {
    assert(segment_count >= 0);
    float prev_x = prev_pt.x, prev_y = prev_pt.y;
    bool normal_set = set_normal_unit_normal(prev_pt, p, res_scale, radius, normal, unit_normal);
    if (!normal_set) {
        if (fn_ptr_eq(capper, butt_capper)) return false;
        *normal = Point::from_xy(radius, 0.0f);
        *unit_normal = Point::from_xy(1.0f, 0.0f);
    }
    if (segment_count == 0) {
        first_normal = *normal; first_unit_normal = *unit_normal;
        first_outer_pt = Point::from_xy(prev_x + normal->x, prev_y + normal->y);
        outer.move_to(first_outer_pt.x, first_outer_pt.y);
        inner.move_to(prev_x - normal->x, prev_y - normal->y);
    } else {
        (joiner)(prev_unit_normal, prev_pt, *unit_normal, radius, inv_miter_limit, prev_is_line, curr_is_line, builders());
    }
    prev_is_line = curr_is_line;
    return true;
}

void PathStroker::post_join_to(Point p, Point normal, Point unit_normal) {
    join_completed = true;
    prev_pt = p; prev_unit_normal = unit_normal; prev_normal = normal;
    segment_count += 1;
}

void PathStroker::line_to(Point p, const PathSegmentsIter* iter) {
    bool teeny_line = prev_pt.equals_within_tolerance(p, SCALAR_NEARLY_ZERO * inv_res_scale);
    if (fn_ptr_eq(capper, butt_capper) && teeny_line) return;
    bool iter_has_valid_tangent = iter ? iter->has_valid_tangent() : false;
    if (teeny_line && (join_completed || iter_has_valid_tangent)) return;
    Point normal = Point::zero(), unit_normal = Point::zero();
    if (!pre_join_to(p, true, &normal, &unit_normal)) return;
    outer.line_to(p.x + normal.x, p.y + normal.y);
    inner.line_to(p.x - normal.x, p.y - normal.y);
    post_join_to(p, normal, unit_normal);
}

void PathStroker::set_ray_points(Point tp, Point* dxy, Point* on_p, Point* tangent) {
    if (!dxy->set_length(radius)) *dxy = Point::from_xy(radius, 0.0f);
    float axis_flip = (float)(int)stroke_type;
    on_p->x = tp.x + axis_flip * dxy->y;
    on_p->y = tp.y - axis_flip * dxy->x;
    if (tangent) { tangent->x = on_p->x + dxy->x; tangent->y = on_p->y + dxy->y; }
}

void PathStroker::quad_perp_ray(const Point quad[3], NormalizedF32 t, Point* tp, Point* on_p, Point* tangent) {
    *tp = path_geometry::eval_quad_at(quad, t);
    Point dxy = path_geometry::eval_quad_tangent_at(quad, t);
    if (dxy.is_zero()) dxy = quad[2] - quad[0];
    set_ray_points(*tp, &dxy, on_p, tangent);
}

void PathStroker::add_degenerate_line(const QuadConstruct* quad_points) {
    if (stroke_type == StrokeType::Outer) outer.line_to(quad_points->quad[2].x, quad_points->quad[2].y);
    else inner.line_to(quad_points->quad[2].x, quad_points->quad[2].y);
}

ResultType PathStroker::stroke_close_enough(const Point stroke[3], const Point ray[2], QuadConstruct* quad_points) {
    NormalizedF32 half = *NormalizedF32::new_(0.5f);
    Point stroke_mid = path_geometry::eval_quad_at(stroke, half);
    if (points_within_dist(ray[0], stroke_mid, inv_res_scale)) {
        if (sharp_angle(quad_points->quad)) return ResultType::Split;
        return ResultType::Quad;
    }
    if (!pt_in_quad_bounds(stroke, ray[0], inv_res_scale)) return ResultType::Split;
    NormalizedF32Exclusive roots[3] = {NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY()};
    size_t roots_len = intersect_quad_ray(ray, stroke, roots);
    if (roots_len != 1) return ResultType::Split;
    Point quad_pt = path_geometry::eval_quad_at(stroke, roots[0].to_normalized());
    float error = inv_res_scale * (1.0f - std::fabs(roots[0].get() - 0.5f) * 2.0f);
    if (points_within_dist(ray[0], quad_pt, error)) {
        if (sharp_angle(quad_points->quad)) return ResultType::Split;
        return ResultType::Quad;
    }
    return ResultType::Split;
}

ResultType PathStroker::intersect_ray(IntersectRayType intersect_ray_type, QuadConstruct* quad_points) {
    Point start = quad_points->quad[0];
    Point end = quad_points->quad[2];
    Point a_len = quad_points->tangent_start - start;
    Point b_len = quad_points->tangent_end - end;
    float denom = a_len.cross(b_len);
    if (denom == 0.0f || !std::isfinite(denom)) {
        quad_points->opposite_tangents = a_len.dot(b_len) < 0.0f;
        return ResultType::Degenerate;
    }
    quad_points->opposite_tangents = false;
    Point ab0 = start - end;
    float numer_a = b_len.cross(ab0);
    float numer_b = a_len.cross(ab0);
    if ((numer_a >= 0.0f) == (numer_b >= 0.0f)) {
        float dist1 = pt_to_line(start, end, quad_points->tangent_end);
        float dist2 = pt_to_line(end, start, quad_points->tangent_start);
        if (std::max(dist1, dist2) <= inv_res_scale_squared) return ResultType::Degenerate;
        return ResultType::Split;
    }
    numer_a /= denom;
    bool valid_divide = numer_a > numer_a - 1.0f;
    if (valid_divide) {
        if (intersect_ray_type == IntersectRayType::CtrlPt) {
            quad_points->quad[1].x = start.x * (1.0f - numer_a) + quad_points->tangent_start.x * numer_a;
            quad_points->quad[1].y = start.y * (1.0f - numer_a) + quad_points->tangent_start.y * numer_a;
        }
        return ResultType::Quad;
    }
    quad_points->opposite_tangents = a_len.dot(b_len) < 0.0f;
    return ResultType::Degenerate;
}

static constexpr int QUAD_RECURSIVE_LIMIT = 3;
static constexpr int RECURSIVE_LIMITS[4] = {5 * 3, 26 * 3, 11 * 3, 11 * 3}; // 3x limits seen in practice

ResultType PathStroker::compare_quad_quad(const Point quad[3], QuadConstruct* quad_points) {
    if (!quad_points->start_set) {
        Point quad_start_pt = Point::zero();
        quad_perp_ray(quad, quad_points->start_t, &quad_start_pt, &quad_points->quad[0], &quad_points->tangent_start);
        quad_points->start_set = true;
    }
    if (!quad_points->end_set) {
        Point quad_end_pt = Point::zero();
        quad_perp_ray(quad, quad_points->end_t, &quad_end_pt, &quad_points->quad[2], &quad_points->tangent_end);
        quad_points->end_set = true;
    }
    ResultType result_type = intersect_ray(IntersectRayType::CtrlPt, quad_points);
    if (result_type != ResultType::Quad) return result_type;
    Point ray0 = Point::zero(), ray1 = Point::zero();
    quad_perp_ray(quad, quad_points->mid_t, &ray1, &ray0, nullptr);
    Point stroke_q[3] = {quad_points->quad[0], quad_points->quad[1], quad_points->quad[2]};
    Point ray[2] = {ray0, ray1};
    return stroke_close_enough(stroke_q, ray, quad_points);
}

void PathStroker::init_quad(StrokeType stroke_type_, NormalizedF32 start, NormalizedF32 end, QuadConstruct* quad_points) {
    stroke_type = stroke_type_;
    found_tangents = false;
    quad_points->init(start, end);
}

bool PathStroker::quad_stroke(const Point quad[3], QuadConstruct* quad_points) {
    ResultType result_type = compare_quad_quad(quad, quad_points);
    if (result_type == ResultType::Quad) {
        PathBuilder* path = (stroke_type == StrokeType::Outer) ? &outer : &inner;
        path->quad_to(quad_points->quad[1].x, quad_points->quad[1].y, quad_points->quad[2].x, quad_points->quad[2].y);
        return true;
    }
    if (result_type == ResultType::Degenerate) { add_degenerate_line(quad_points); return true; }
    recursion_depth += 1;
    if (recursion_depth > RECURSIVE_LIMITS[QUAD_RECURSIVE_LIMIT]) return false;
    QuadConstruct half;
    half.init_with_start(*quad_points);
    if (!quad_stroke(quad, &half)) return false;
    QuadConstruct half2;
    half2.init_with_end(*quad_points);
    if (!quad_stroke(quad, &half2)) return false;
    recursion_depth -= 1;
    return true;
}

void PathStroker::quad_to(Point p1, Point p2) {
    Point quad[3] = {prev_pt, p1, p2};
    auto [reduction, reduction_type] = check_quad_linear(quad);
    if (reduction_type == ReductionType::Point) { line_to(p2, nullptr); return; }
    if (reduction_type == ReductionType::Line) { line_to(p2, nullptr); return; }
    if (reduction_type == ReductionType::Degenerate) {
        line_to(reduction, nullptr);
        auto save_joiner = joiner;
        joiner = round_joiner;
        line_to(p2, nullptr);
        joiner = save_joiner;
        return;
    }
    assert(reduction_type == ReductionType::Quad);
    Point normal_ab = Point::zero(), unit_ab = Point::zero(), normal_bc = Point::zero(), unit_bc = Point::zero();
    if (!pre_join_to(p1, false, &normal_ab, &unit_ab)) { line_to(p2, nullptr); return; }
    QuadConstruct quad_points;
    init_quad(StrokeType::Outer, *NormalizedF32::new_(0.0f), *NormalizedF32::new_(1.0f), &quad_points);
    quad_stroke(quad, &quad_points);
    QuadConstruct quad_points2;
    init_quad(StrokeType::Inner, *NormalizedF32::new_(0.0f), *NormalizedF32::new_(1.0f), &quad_points2);
    quad_stroke(quad, &quad_points2);
    bool ok = set_normal_unit_normal(quad[1], quad[2], res_scale, radius, &normal_bc, &unit_bc);
    if (!ok) { normal_bc = normal_ab; unit_bc = unit_ab; }
    post_join_to(p2, normal_bc, unit_bc);
}

static bool cubic_in_line(const Point cubic[4]) {
    float pt_max = -1.0f;
    int outer1 = 0;
    int outer2 = 0;
    for (int index = 0; index < 3; ++index) {
        for (int inner = index + 1; inner < 4; ++inner) {
            Point test_diff = cubic[inner] - cubic[index];
            float test_max = std::max(std::fabs(test_diff.x), std::fabs(test_diff.y));
            if (pt_max < test_max) {
                outer1 = index;
                outer2 = inner;
                pt_max = test_max;
            }
        }
    }
    assert(outer1 <= 2);
    assert(outer2 >= 1 && outer2 <= 3);
    assert(outer1 < outer2);
    int mid1 = (1 + (2 >> outer2)) >> outer1;
    assert(mid1 <= 2);
    assert(outer1 != mid1 && outer2 != mid1);
    int mid2 = outer1 ^ outer2 ^ mid1;
    assert(mid2 >= 1 && mid2 <= 3);
    assert(mid2 != outer1 && mid2 != outer2 && mid2 != mid1);
    assert(((1 << outer1) | (1 << outer2) | (1 << mid1) | (1 << mid2)) == 0x0f);
    float line_slop = pt_max * pt_max * 0.00001f; // this multiplier is pulled out of the air

    return pt_to_line(cubic[mid1], cubic[outer1], cubic[outer2]) <= line_slop
        && pt_to_line(cubic[mid2], cubic[outer1], cubic[outer2]) <= line_slop;
}

static ReductionType check_cubic_linear(const Point cubic[4], Point reduction[3], Point* tangent_pt) {
    bool degenerate_ab = degenerate_vector(cubic[1] - cubic[0]);
    bool degenerate_bc = degenerate_vector(cubic[2] - cubic[1]);
    bool degenerate_cd = degenerate_vector(cubic[3] - cubic[2]);
    if (degenerate_ab & degenerate_bc & degenerate_cd) {
        return ReductionType::Point;
    }

    if ((int)degenerate_ab + (int)degenerate_bc + (int)degenerate_cd == 2) {
        return ReductionType::Line;
    }

    if (!cubic_in_line(cubic)) {
        if (tangent_pt) {
            *tangent_pt = degenerate_ab ? cubic[2] : cubic[1];
        }
        return ReductionType::Quad;
    }

    NormalizedF32 t_values[3] = {*NormalizedF32::new_(0.0f), *NormalizedF32::new_(0.0f), *NormalizedF32::new_(0.0f)};
    size_t t_count = path_geometry::find_cubic_max_curvature(cubic, t_values);
    size_t r_count = 0;
    // Now loop over the t-values, and reject any that evaluate to either end-point
    for (size_t i = 0; i < t_count; ++i) {
        float t = t_values[i].get();
        if (0.0f >= t || t >= 1.0f) {
            continue;
        }

        reduction[r_count] = path_geometry::eval_cubic_pos_at(cubic, t_values[i]);
        if (reduction[r_count] != cubic[0] && reduction[r_count] != cubic[3]) {
            r_count += 1;
        }
    }

    switch (r_count) {
        case 0: return ReductionType::Line;
        case 1: return ReductionType::Degenerate;
        case 2: return ReductionType::Degenerate2;
        case 3: return ReductionType::Degenerate3;
        default: assert(false); return ReductionType::Line;
    }
}

void PathStroker::cubic_perp_ray(const Point cubic[4], NormalizedF32 t, Point* t_pt, Point* on_pt, Point* tangent) {
    *t_pt = path_geometry::eval_cubic_pos_at(cubic, t);
    Point dxy = path_geometry::eval_cubic_tangent_at(cubic, t);

    Point chopped[7] = {};
    if (dxy.x == 0.0f && dxy.y == 0.0f) {
        const Point* c_points = cubic;
        if (scalar::is_nearly_zero(t.get())) {
            dxy = cubic[2] - cubic[0];
        } else if (scalar::is_nearly_zero(1.0f - t.get())) {
            dxy = cubic[3] - cubic[1];
        } else {
            // If the cubic inflection falls on the cusp, subdivide the cubic
            // to find the tangent at that point.
            auto tt = NormalizedF32Exclusive::new_(t.get());
            if (tt) {
                path_geometry::chop_cubic_at2(cubic, *tt, chopped);
                dxy = chopped[3] - chopped[2];
                if (dxy.x == 0.0f && dxy.y == 0.0f) {
                    dxy = chopped[3] - chopped[1];
                    c_points = chopped;
                }
            }
        }

        if (dxy.x == 0.0f && dxy.y == 0.0f) {
            dxy = c_points[3] - c_points[0];
        }
    }

    set_ray_points(*t_pt, &dxy, on_pt, tangent);
}

void PathStroker::set_cubic_end_normal(const Point cubic[4], Point normal_ab, Point unit_normal_ab, Point* normal_cd, Point* unit_normal_cd) {
    Point ab = cubic[1] - cubic[0];
    Point cd = cubic[3] - cubic[2];

    bool degenerate_ab = degenerate_vector(ab);
    bool degenerate_cb = degenerate_vector(cd);

    if (degenerate_ab && degenerate_cb) {
        *normal_cd = normal_ab;
        *unit_normal_cd = unit_normal_ab;
        return;
    }

    if (degenerate_ab) {
        ab = cubic[2] - cubic[0];
        degenerate_ab = degenerate_vector(ab);
    }

    if (degenerate_cb) {
        cd = cubic[3] - cubic[1];
        degenerate_cb = degenerate_vector(cd);
    }

    if (degenerate_ab || degenerate_cb) {
        *normal_cd = normal_ab;
        *unit_normal_cd = unit_normal_ab;
        return;
    }

    bool res = set_normal_unit_normal2(cd, radius, normal_cd, unit_normal_cd);
    assert(res);
    (void)res;
}

void PathStroker::cubic_quad_ends(const Point cubic[4], QuadConstruct* quad_points) {
    if (!quad_points->start_set) {
        Point cubic_start_pt = Point::zero();
        cubic_perp_ray(cubic, quad_points->start_t, &cubic_start_pt, &quad_points->quad[0], &quad_points->tangent_start);
        quad_points->start_set = true;
    }

    if (!quad_points->end_set) {
        Point cubic_end_pt = Point::zero();
        cubic_perp_ray(cubic, quad_points->end_t, &cubic_end_pt, &quad_points->quad[2], &quad_points->tangent_end);
        quad_points->end_set = true;
    }
}

ResultType PathStroker::tangents_meet(const Point cubic[4], QuadConstruct* quad_points) {
    cubic_quad_ends(cubic, quad_points);
    return intersect_ray(IntersectRayType::ResultType_, quad_points);
}

ResultType PathStroker::compare_quad_cubic(const Point cubic[4], QuadConstruct* quad_points) {
    // get the quadratic approximation of the stroke
    cubic_quad_ends(cubic, quad_points);
    ResultType result_type = intersect_ray(IntersectRayType::CtrlPt, quad_points);
    if (result_type != ResultType::Quad) {
        return result_type;
    }

    // project a ray from the curve to the stroke
    // points near midpoint on quad, midpoint on cubic
    Point ray0 = Point::zero();
    Point ray1 = Point::zero();
    cubic_perp_ray(cubic, quad_points->mid_t, &ray1, &ray0, nullptr);
    Point stroke[3] = {quad_points->quad[0], quad_points->quad[1], quad_points->quad[2]};
    Point ray[2] = {ray0, ray1};
    return stroke_close_enough(stroke, ray, quad_points);
}

void PathStroker::cubic_quad_mid(const Point cubic[4], QuadConstruct* quad_points, Point* mid) {
    Point cubic_mid_pt = Point::zero();
    cubic_perp_ray(cubic, quad_points->mid_t, &cubic_mid_pt, mid, nullptr);
}

bool PathStroker::cubic_mid_on_line(const Point cubic[4], QuadConstruct* quad_points) {
    Point stroke_mid = Point::zero();
    cubic_quad_mid(cubic, quad_points, &stroke_mid);
    float dist = pt_to_line(stroke_mid, quad_points->quad[0], quad_points->quad[2]);
    return dist < inv_res_scale_squared;
}

bool PathStroker::cubic_stroke(const Point cubic[4], QuadConstruct* quad_points) {
    if (!found_tangents) {
        ResultType result_type = tangents_meet(cubic, quad_points);
        if (result_type != ResultType::Quad) {
            bool ok = points_within_dist(quad_points->quad[0], quad_points->quad[2], inv_res_scale);
            if ((result_type == ResultType::Degenerate || ok) && cubic_mid_on_line(cubic, quad_points)) {
                add_degenerate_line(quad_points);
                return true;
            }
        } else {
            found_tangents = true;
        }
    }

    if (found_tangents) {
        ResultType result_type = compare_quad_cubic(cubic, quad_points);
        if (result_type == ResultType::Quad) {
            const Point* stroke = quad_points->quad;
            if (stroke_type == StrokeType::Outer) {
                outer.quad_to(stroke[1].x, stroke[1].y, stroke[2].x, stroke[2].y);
            } else {
                inner.quad_to(stroke[1].x, stroke[1].y, stroke[2].x, stroke[2].y);
            }
            return true;
        }

        if (result_type == ResultType::Degenerate) {
            if (!quad_points->opposite_tangents) {
                add_degenerate_line(quad_points);
                return true;
            }
        }
    }

    if (!std::isfinite(quad_points->quad[2].x) || !std::isfinite(quad_points->quad[2].y)) {
        return false; // just abort if projected quad isn't representable
    }

    recursion_depth += 1;
    if (recursion_depth > RECURSIVE_LIMITS[found_tangents ? 1 : 0]) {
        return false; // just abort if projected quad isn't representable
    }

    QuadConstruct half;
    if (!half.init_with_start(*quad_points)) {
        add_degenerate_line(quad_points);
        recursion_depth -= 1;
        return true;
    }

    if (!cubic_stroke(cubic, &half)) {
        return false;
    }

    if (!half.init_with_end(*quad_points)) {
        add_degenerate_line(quad_points);
        recursion_depth -= 1;
        return true;
    }

    if (!cubic_stroke(cubic, &half)) {
        return false;
    }

    recursion_depth -= 1;
    return true;
}

void PathStroker::cubic_to(Point pt1, Point pt2, Point pt3) {
    Point cubic[4] = {prev_pt, pt1, pt2, pt3};
    Point reduction[3] = {Point::zero(), Point::zero(), Point::zero()};
    Point tangent_pt = Point::zero();
    ReductionType reduction_type = check_cubic_linear(cubic, reduction, &tangent_pt);
    if (reduction_type == ReductionType::Point) {
        // If the stroke consists of a moveTo followed by a degenerate curve, treat it
        // as if it were followed by a zero-length line. Lines without length
        // can have square and round end caps.
        line_to(pt3, nullptr);
        return;
    }

    if (reduction_type == ReductionType::Line) {
        line_to(pt3, nullptr);
        return;
    }

    if (reduction_type >= ReductionType::Degenerate && reduction_type <= ReductionType::Degenerate3) {
        line_to(reduction[0], nullptr);
        JoinProc save_joiner = joiner;
        joiner = round_joiner;
        if (reduction_type >= ReductionType::Degenerate2) {
            line_to(reduction[1], nullptr);
        }

        if (reduction_type == ReductionType::Degenerate3) {
            line_to(reduction[2], nullptr);
        }

        line_to(pt3, nullptr);
        joiner = save_joiner;
        return;
    }

    assert(reduction_type == ReductionType::Quad);
    Point normal_ab = Point::zero();
    Point unit_ab = Point::zero();
    Point normal_cd = Point::zero();
    Point unit_cd = Point::zero();
    if (!pre_join_to(tangent_pt, false, &normal_ab, &unit_ab)) {
        line_to(pt3, nullptr);
        return;
    }

    NormalizedF32Exclusive t_values[3] = {NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY(), NormalizedF32Exclusive::ANY()};
    size_t t_count = path_geometry::find_cubic_inflections(cubic, t_values);
    NormalizedF32 last_t = *NormalizedF32::new_(0.0f);
    for (size_t index = 0; index <= t_count; ++index) {
        NormalizedF32 next_t = (index < t_count) ? t_values[index].to_normalized() : *NormalizedF32::new_(1.0f);

        QuadConstruct quad_points;
        init_quad(StrokeType::Outer, last_t, next_t, &quad_points);
        cubic_stroke(cubic, &quad_points);
        init_quad(StrokeType::Inner, last_t, next_t, &quad_points);
        cubic_stroke(cubic, &quad_points);
        last_t = next_t;
    }

    if (auto cusp = path_geometry::find_cubic_cusp(cubic)) {
        Point cusp_loc = path_geometry::eval_cubic_pos_at(cubic, cusp->to_normalized());
        cusper.push_circle(cusp_loc.x, cusp_loc.y, radius);
    }

    // emit the join even if one stroke succeeded but the last one failed
    // this avoids reversing an inner stroke with a partial path followed by another moveto
    set_cubic_end_normal(cubic, normal_ab, unit_ab, &normal_cd, &unit_cd);

    post_join_to(pt3, normal_cd, unit_cd);
}

void PathStroker::close(bool is_line) { finish_contour(true, is_line); }

void PathStroker::finish_contour(bool close_, bool curr_is_line) {
    if (segment_count > 0) {
        if (close_) {
            (joiner)(prev_unit_normal, prev_pt, first_unit_normal, radius, inv_miter_limit, prev_is_line, curr_is_line, builders());
            outer.close();
            auto pt = inner.last_point().value_or(Point::zero());
            outer.move_to(pt.x, pt.y);
            outer.reverse_path_to(inner);
            outer.close();
        } else {
            auto pt = inner.last_point().value_or(Point::zero());
            const PathBuilder* other_path = curr_is_line ? &inner : nullptr;
            (capper)(prev_pt, prev_normal, pt, other_path, &outer);
            outer.reverse_path_to(inner);
            const PathBuilder* other_path2 = prev_is_line ? &inner : nullptr;
            (capper)(first_pt, -first_normal, first_outer_pt, other_path2, &outer);
            outer.close();
        }
        if (!cusper.is_empty()) { outer.push_path_builder(cusper); cusper.clear(); }
    }
    inner.clear();
    segment_count = -1;
    first_outer_pt_index_in_contour = outer.points.size();
}

std::optional<Path> PathStroker::finish(bool is_line) {
    finish_contour(false, is_line);
    PathBuilder buf;
    std::swap(outer, buf);
    return std::move(buf).finish();
}

std::optional<Path> Path::stroke(const Stroke& stroke, float resolution_scale) const {
    PathStroker stroker = PathStroker::new_();
    return stroker.stroke(*this, stroke, resolution_scale);
}

} // namespace tiny_skia_path
