// Port of tiny-skia-path/src/stroker.rs

#pragma once

#include <optional>
#include <functional>
#include "lib.hpp"
#include "dash.hpp"
#include "path_builder.hpp"
#include "path.hpp"

namespace tiny_skia_path {

struct Transform;

enum class LineCap {
    Butt,
    Round,
    Square,
};

enum class LineJoin {
    Miter,
    MiterClip,
    Round,
    Bevel,
};

struct Stroke {
    float width = 1.0f;
    float miter_limit = 4.0f;
    LineCap line_cap = LineCap::Butt;
    LineJoin line_join = LineJoin::Miter;
    std::optional<StrokeDash> dash = std::nullopt;
};

enum class ReductionType {
    Point,
    Line,
    Quad,
    Degenerate,
    Degenerate2,
    Degenerate3,
};

enum class StrokeType {
    Outer = 1,
    Inner = -1,
};

struct PathStroker;

struct SwappableBuilders {
    PathBuilder* inner = nullptr;
    PathBuilder* outer = nullptr;
    void swap() { std::swap(inner, outer); }
};

enum class ResultType { Split, Degenerate, Quad };
enum class IntersectRayType { CtrlPt, ResultType_ };

struct QuadConstruct {
    Point quad[3] = {};
    Point tangent_start = Point::zero();
    Point tangent_end = Point::zero();
    NormalizedF32 start_t = *NormalizedF32::new_(0.0f);
    NormalizedF32 mid_t = *NormalizedF32::new_(0.0f);
    NormalizedF32 end_t = *NormalizedF32::new_(0.0f);
    bool start_set = false;
    bool end_set = false;
    bool opposite_tangents = false;

    bool init(NormalizedF32 start, NormalizedF32 end);
    bool init_with_start(const QuadConstruct& parent);
    bool init_with_end(const QuadConstruct& parent);
};

using CapProc = void (*)(Point pivot, Point normal, Point stop, const PathBuilder* other_path, PathBuilder* path);
using JoinProc = void (*)(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders);

void butt_capper(Point, Point, Point stop, const PathBuilder*, PathBuilder* path);
void round_capper(Point pivot, Point normal, Point stop, const PathBuilder*, PathBuilder* path);
void square_capper(Point pivot, Point normal, Point stop, const PathBuilder* other_path, PathBuilder* path);

void bevel_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders);
void round_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders);
void miter_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders);
void miter_clip_joiner(Point before_unit_normal, Point pivot, Point after_unit_normal, float radius, float inv_miter_limit, bool prev_is_line, bool curr_is_line, SwappableBuilders builders);

bool set_normal_unit_normal(Point before, Point after, float scale, float radius, Point* normal, Point* unit_normal);
bool set_normal_unit_normal2(Point vec, float radius, Point* normal, Point* unit_normal);
bool fn_ptr_eq(CapProc f1, CapProc f2);

CapProc cap_factory(LineCap cap);
JoinProc join_factory(LineJoin join);

struct PathStroker {
    float radius = 0.0f;
    float inv_miter_limit = 0.0f;
    float res_scale = 1.0f;
    float inv_res_scale = 1.0f;
    float inv_res_scale_squared = 1.0f;

    Point first_normal = Point::zero();
    Point prev_normal = Point::zero();
    Point first_unit_normal = Point::zero();
    Point prev_unit_normal = Point::zero();

    Point first_pt = Point::zero();
    Point prev_pt = Point::zero();

    Point first_outer_pt = Point::zero();
    size_t first_outer_pt_index_in_contour = 0;
    int32_t segment_count = -1;
    bool prev_is_line = false;

    CapProc capper = butt_capper;
    JoinProc joiner = miter_joiner;

    PathBuilder inner;
    PathBuilder outer;
    PathBuilder cusper;

    StrokeType stroke_type = StrokeType::Outer;

    int32_t recursion_depth = 0;
    bool found_tangents = false;
    bool join_completed = false;

    static PathStroker new_();
    static float compute_resolution_scale(const Transform& ts);

    std::optional<Path> stroke(const Path& path, const Stroke& stroke, float resolution_scale);

private:
    std::optional<Path> stroke_inner(const Path& path, NonZeroPositiveF32 width, float miter_limit, LineCap line_cap, LineJoin line_join, float res_scale);
    SwappableBuilders builders() { return SwappableBuilders{&inner, &outer}; }
    Point move_to_pt() const { return first_pt; }
    void move_to(Point p);
    void line_to(Point p, const PathSegmentsIter* iter);
    void quad_to(Point p1, Point p2);
    void cubic_to(Point pt1, Point pt2, Point pt3);
    void close(bool is_line);
    void finish_contour(bool close, bool curr_is_line);
    bool pre_join_to(Point p, bool curr_is_line, Point* normal, Point* unit_normal);
    void post_join_to(Point p, Point normal, Point unit_normal);
    void init_quad(StrokeType stroke_type, NormalizedF32 start, NormalizedF32 end, QuadConstruct* quad_points);
    bool quad_stroke(const Point quad[3], QuadConstruct* quad_points);
    ResultType compare_quad_quad(const Point quad[3], QuadConstruct* quad_points);
    void set_ray_points(Point tp, Point* dxy, Point* on_p, Point* tangent);
    void quad_perp_ray(const Point quad[3], NormalizedF32 t, Point* tp, Point* on_p, Point* tangent);
    void add_degenerate_line(const QuadConstruct* quad_points);
    ResultType stroke_close_enough(const Point stroke[3], const Point ray[2], QuadConstruct* quad_points);
    ResultType intersect_ray(IntersectRayType intersect_ray_type, QuadConstruct* quad_points);
    ResultType tangents_meet(const Point cubic[4], QuadConstruct* quad_points);
    bool cubic_stroke(const Point cubic[4], QuadConstruct* quad_points);
    bool cubic_mid_on_line(const Point cubic[4], QuadConstruct* quad_points);
    void cubic_quad_mid(const Point cubic[4], QuadConstruct* quad_points, Point* mid);
    void cubic_perp_ray(const Point cubic[4], NormalizedF32 t, Point* t_pt, Point* on_pt, Point* tangent);
    void set_cubic_end_normal(const Point cubic[4], Point normal_ab, Point unit_normal_ab, Point* normal_cd, Point* unit_normal_cd);
    ResultType compare_quad_cubic(const Point cubic[4], QuadConstruct* quad_points);
    void cubic_quad_ends(const Point cubic[4], QuadConstruct* quad_points);
    std::optional<Path> finish(bool is_line);
    bool has_only_move_to() const { return segment_count == 0; }
    bool is_current_contour_empty() const;
};

} // namespace tiny_skia_path
