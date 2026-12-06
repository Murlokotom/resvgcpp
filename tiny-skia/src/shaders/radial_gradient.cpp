#include "shaders/radial_gradient.hpp"

#include <cmath>
#include <utility>

#include "pipeline/mod.hpp"
#include "pipeline/stage.hpp"

namespace tiny_skia {

using tiny_skia_path::scalar::is_nearly_zero;
using tiny_skia_path::scalar::is_nearly_equal;
using tiny_skia_path::scalar::is_nearly_equal_within_tolerance;
using tiny_skia_path::scalar::is_nearly_zero_within_tolerance;

namespace {

// Port of radial_gradient.rs from_poly2.
Transform from_poly2(Point p0, Point p1) {
    return Transform::from_row(
        p1.y - p0.y,
        p0.x - p1.x,
        p1.x - p0.x,
        p1.y - p0.y,
        p0.x,
        p0.y);
}

// Port of radial_gradient.rs ts_from_poly_to_poly.
std::optional<Transform> ts_from_poly_to_poly(Point src1, Point src2, Point dst1, Point dst2) {
    Transform tmp = from_poly2(src1, src2);
    auto res = tmp.invert();
    if (!res) return std::nullopt;
    Transform tmp2 = from_poly2(dst1, dst2);
    return tmp2.pre_concat(*res);
}

// Port of radial_gradient.rs map_to_unit_x.
std::optional<Transform> map_to_unit_x(Point origin, Point x_is_one) {
    return ts_from_poly_to_poly(origin, x_is_one, Point::from_xy(0.0f, 0.0f), Point::from_xy(1.0f, 0.0f));
}

} // namespace

// Port of radial_gradient.rs FocalData::set.
bool FocalData::set(float r0_in, float r1_in, Transform& matrix) {
    float r0 = r0_in;
    float r1v = r1_in;

    is_swapped = false;
    focal_x = r0 / (r0 - r1v);

    if (is_nearly_zero(focal_x - 1.0f)) {
        // swap r0, r1
        matrix = matrix.post_translate(-1.0f, 0.0f).post_scale(-1.0f, 1.0f);
        std::swap(r0, r1v);

        focal_x = 0.0f; // because r0 is now 0
        is_swapped = true;
    }

    // Map {focal point, (1, 0)} to {(0, 0), (1, 0)}
    Point from[2] = {Point::from_xy(focal_x, 0.0f), Point::from_xy(1.0f, 0.0f)};
    Point to[2] = {Point::from_xy(0.0f, 0.0f), Point::from_xy(1.0f, 0.0f)};

    auto focal_matrix = ts_from_poly_to_poly(from[0], from[1], to[0], to[1]);
    if (!focal_matrix) return false;

    matrix = matrix.post_concat(*focal_matrix);
    r1 = r1v / std::fabs(1.0f - focal_x); // focalMatrix has a scale of 1/(1-f).

    // The following transformations are just to accelerate the shader computation by saving
    // some arithmetic operations.
    if (is_focal_on_circle()) {
        matrix = matrix.post_scale(0.5f, 0.5f);
    } else {
        matrix = matrix.post_scale(
            r1 / (r1 * r1 - 1.0f),
            1.0f / std::sqrt(std::fabs(r1 * r1 - 1.0f)));
    }

    matrix = matrix.post_scale(std::fabs(1.0f - focal_x), std::fabs(1.0f - focal_x)); // scale |1 - f|

    return true;
}

// Port of radial_gradient.rs FocalData::is_focal_on_circle.
bool FocalData::is_focal_on_circle() const {
    return is_nearly_zero(1.0f - r1);
}

// Port of radial_gradient.rs FocalData::is_well_behaved.
bool FocalData::is_well_behaved() const {
    return !is_focal_on_circle() && r1 > 1.0f;
}

// Port of radial_gradient.rs FocalData::is_natively_focal.
bool FocalData::is_natively_focal() const {
    return is_nearly_zero(focal_x);
}

namespace {

// Port of radial_gradient.rs create.
std::optional<Shader> create(Point c0, float r0, Point c1, float r1,
                             std::vector<GradientStop> stops, SpreadMode mode, Transform transform) {
    auto g = std::make_shared<RadialGradient>();
    GradientType gradient_type;
    Transform gradient_matrix;

    if (is_nearly_zero((c0 - c1).length())) {
        if (is_nearly_zero(std::max(r0, r1)) || is_nearly_equal(r0, r1)) {
            // Degenerate case; avoid dividing by zero. Should have been caught
            // by caller but just in case, recheck here.
            return std::nullopt;
        }

        // Concentric case: we can pretend we're radial (with a tiny twist).
        float scale = 1.0f / std::max(r0, r1);
        gradient_matrix = Transform::from_translate(-c1.x, -c1.y).post_scale(scale, scale);
        gradient_type.kind = GradientType::Kind::Radial;
        gradient_type.radius1 = r0;
        gradient_type.radius2 = r1;
    } else {
        auto m = map_to_unit_x(c0, c1);
        if (!m) return std::nullopt;
        gradient_matrix = *m;
        float d_center = (c0 - c1).length();
        if (is_nearly_zero(r0 - r1)) {
            float scaled_r0 = r0 / d_center;
            gradient_type.kind = GradientType::Kind::Strip;
            gradient_type.scaled_r0 = scaled_r0;
        } else {
            gradient_type.kind = GradientType::Kind::Focal;
            gradient_type.focal = FocalData{};
        }
    }
    if (gradient_type.kind == GradientType::Kind::Focal) {
        float d_center = (c0 - c1).length();
        if (!gradient_type.focal.set(r0 / d_center, r1 / d_center, gradient_matrix)) {
            return std::nullopt;
        }
    }

    g->base = Gradient::new_(std::move(stops), mode, transform, gradient_matrix);
    g->gradient_type = gradient_type;
    return Shader::RadialGradientShader(g);
}

} // namespace

// Port of radial_gradient.rs RadialGradient::new.
std::optional<Shader> RadialGradient::new_(Point start_point, float start_radius, Point end_point,
                                          float end_radius, std::vector<GradientStop> stops,
                                          SpreadMode mode, Transform transform) {
    if (start_radius < 0.0f || end_radius < 0.0f) {
        return std::nullopt;
    }

    if (stops.empty()) return std::nullopt;
    if (stops.size() == 1) return Shader::SolidColor(stops[0].color);

    if (!transform.invert()) return std::nullopt;

    float length = (start_point - end_point).length();
    if (!std::isfinite(length)) {
        return std::nullopt;
    }
    if (is_nearly_zero_within_tolerance(length, DEGENERATE_THRESHOLD)) {
        if (is_nearly_equal_within_tolerance(start_radius, end_radius, DEGENERATE_THRESHOLD)) {
            // Degenerate case, where the interpolation region area approaches zero. The proper
            // behavior depends on the tile mode, which is consistent with the default degenerate
            // gradient behavior, except when mode = clamp and the radii > 0.
            if (mode == SpreadMode::Pad && end_radius > DEGENERATE_THRESHOLD) {
                // The interpolation region becomes an infinitely thin ring at the radius, so the
                // final gradient will be the first color repeated from p=0 to 1, and then a hard
                // stop switching to the last color at p=1.
                Color start_color = stops.front().color;
                Color end_color = stops.back().color;
                std::vector<GradientStop> new_stops; // Reuse allocation from stops.
                new_stops.clear();
                new_stops.push_back(GradientStop::new_(0.0f, start_color));
                new_stops.push_back(GradientStop::new_(1.0f, start_color));
                new_stops.push_back(GradientStop::new_(1.0f, end_color));
                // If the center positions are the same, then the gradient is the radial variant
                // of a 2 pt conical gradient, an actual radial gradient (startRadius == 0), or
                // it is fully degenerate (startRadius == endRadius).
                // We can treat this gradient as a simple radial, which is faster. If we got
                // here, we know that endRadius is not equal to 0, so this produces a meaningful
                // gradient
                return new_radial_unchecked(start_point, end_radius, std::move(new_stops), mode,
                                            transform);
            }
            // TODO: Consider making a degenerate gradient
            return std::nullopt;
        }

        if (is_nearly_zero_within_tolerance(start_radius, DEGENERATE_THRESHOLD)) {
            // If the center positions are the same, then the gradient
            // is the radial variant of a 2 pt conical gradient,
            // an actual radial gradient (startRadius == 0),
            // or it is fully degenerate (startRadius == endRadius).
            // We can treat this gradient as a simple radial, which is faster. If we got here,
            // we know that endRadius is not equal to 0, so this produces a meaningful gradient.
            return new_radial_unchecked(start_point, end_radius, std::move(stops), mode, transform);
        }
    }

    return create(start_point, start_radius, end_point, end_radius, std::move(stops), mode, transform);
}

// Port of radial_gradient.rs RadialGradient::new_radial_unchecked.
std::optional<Shader> RadialGradient::new_radial_unchecked(Point center, float radius,
                                                           std::vector<GradientStop> stops,
                                                           SpreadMode mode, Transform transform) {
    float inv = 1.0f / radius;
    auto points_to_unit = Transform::from_translate(-center.x, -center.y).post_scale(inv, inv);

    auto g = std::make_shared<RadialGradient>();
    g->base = Gradient::new_(std::move(stops), mode, transform, points_to_unit);
    g->gradient_type.kind = GradientType::Kind::Radial;
    g->gradient_type.radius1 = 0.0f;
    g->gradient_type.radius2 = radius;
    return Shader::RadialGradientShader(g);
}

// Port of radial_gradient.rs RadialGradient::push_stages.
bool RadialGradient::push_stages(ColorSpace cs, pipeline::RasterPipelineBuilder& p) const {
    float p0 = 1.0f;
    float p1 = 0.0f;
    switch (gradient_type.kind) {
        case GradientType::Kind::Radial: {
            if (gradient_type.radius1 == 0.0f) {
                p0 = 1.0f;
                p1 = 0.0f;
            } else {
                float d_radius = gradient_type.radius2 - gradient_type.radius1;
                // For concentric gradients: t = t * scale + bias
                p0 = std::max(gradient_type.radius1, gradient_type.radius2) / d_radius;
                p1 = -gradient_type.radius1 / d_radius;
            }
            break;
        }
        case GradientType::Kind::Strip: {
            p0 = gradient_type.scaled_r0 * gradient_type.scaled_r0;
            p1 = 0.0f; /* unused */
            break;
        }
        case GradientType::Kind::Focal: {
            p0 = 1.0f / gradient_type.focal.r1;
            p1 = gradient_type.focal.focal_x;
            break;
        }
    }

    p.ctx.two_point_conical_gradient = pipeline::TwoPointConicalGradientCtx{};
    p.ctx.two_point_conical_gradient.p0 = p0;
    p.ctx.two_point_conical_gradient.p1 = p1;

    return base.push_stages(
        p, cs,
        [&](pipeline::RasterPipelineBuilder& pb) {
            switch (gradient_type.kind) {
                case GradientType::Kind::Radial: {
                    pb.push(pipeline::Stage::XYToRadius);
                    // Apply scale/bias to map t from [0, 1] based on r_max to proper t where
                    // t=0 at r0 and t=1 at r1
                    if (!(p0 == 1.0f && p1 == 0.0f)) {
                        pb.push(pipeline::Stage::ApplyConcentricScaleBias);
                    }
                    break;
                }
                case GradientType::Kind::Strip: {
                    pb.push(pipeline::Stage::XYTo2PtConicalStrip);
                    pb.push(pipeline::Stage::Mask2PtConicalNan);
                    break;
                }
                case GradientType::Kind::Focal: {
                    FocalData fd = gradient_type.focal;
                    if (fd.is_focal_on_circle()) {
                        pb.push(pipeline::Stage::XYTo2PtConicalFocalOnCircle);
                    } else if (fd.is_well_behaved()) {
                        pb.push(pipeline::Stage::XYTo2PtConicalWellBehaved);
                    } else if (fd.is_swapped || (1.0f - fd.focal_x) < 0.0f) {
                        pb.push(pipeline::Stage::XYTo2PtConicalSmaller);
                    } else {
                        pb.push(pipeline::Stage::XYTo2PtConicalGreater);
                    }

                    if (!fd.is_well_behaved()) {
                        pb.push(pipeline::Stage::Mask2PtConicalDegenerates);
                    }

                    if ((1.0f - fd.focal_x) < 0.0f) {
                        pb.push(pipeline::Stage::NegateX);
                    }

                    if (!fd.is_natively_focal()) {
                        pb.push(pipeline::Stage::Alter2PtConicalCompensateFocal);
                    }

                    if (fd.is_swapped) {
                        pb.push(pipeline::Stage::Alter2PtConicalUnswap);
                    }
                    break;
                }
            }
        },
        [&](pipeline::RasterPipelineBuilder& pb) {
            switch (gradient_type.kind) {
                case GradientType::Kind::Strip:
                    pb.push(pipeline::Stage::ApplyVectorMask);
                    break;
                case GradientType::Kind::Focal:
                    if (!gradient_type.focal.is_well_behaved()) {
                        pb.push(pipeline::Stage::ApplyVectorMask);
                    }
                    break;
                default:
                    break;
            }
        });
}

} // namespace tiny_skia
