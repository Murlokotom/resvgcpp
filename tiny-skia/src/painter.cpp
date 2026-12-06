#include "painter.hpp"
#include "pixmap.hpp"
#include "mask.hpp"
#include "scan/mod.hpp"
#include "scan/path.hpp"
#include "scan/path_aa.hpp"
#include "scan/hairline.hpp"
#include "scan/hairline_aa.hpp"
#include "pipeline/blitter.hpp"
#include "path_builder.hpp"
#include "shaders/pattern.hpp"
#include <algorithm>
#include <cmath>

namespace tiny_skia {

static bool is_too_big_for_math(const Path& path) {
    const float SCALE_DOWN_TO_ALLOW_FOR_SMALL_MULTIPLIES = 0.25f;
    const float MAX = 3.402823466e+38f * SCALE_DOWN_TO_ALLOW_FOR_SMALL_MULTIPLIES;
    auto b = path.bounds();
    return !(b.left() >= -MAX && b.top() >= -MAX && b.right() <= MAX && b.bottom() <= MAX);
}

struct DrawTiler {
    static constexpr uint32_t MAX_DIMENSIONS = 8192 - 1;
    uint32_t image_width = 0, image_height = 0, x_offset = 0, y_offset = 0;
    bool finished = false;

    static bool required(uint32_t image_width, uint32_t image_height) {
        return image_width > MAX_DIMENSIONS || image_height > MAX_DIMENSIONS;
    }

    static std::optional<DrawTiler> new_(uint32_t image_width, uint32_t image_height) {
        if (!required(image_width, image_height)) return std::nullopt;
        DrawTiler t; t.image_width = image_width; t.image_height = image_height; return t;
    }

    std::optional<ScreenIntRect> next() {
        if (finished) return std::nullopt;
        if (x_offset < image_width && y_offset < image_height) {
            uint32_t h = (y_offset < image_height) ? std::min(image_height - y_offset, MAX_DIMENSIONS) : image_height;
            auto r = ScreenIntRect::from_xywh_safe(x_offset, y_offset,
                *LengthU32::new_(std::min(image_width - x_offset, MAX_DIMENSIONS)),
                *LengthU32::new_(h));
            x_offset += MAX_DIMENSIONS;
            if (x_offset >= image_width) { x_offset = 0; y_offset += MAX_DIMENSIONS; }
            return r;
        }
        finished = true;
        return std::nullopt;
    }
};

static float fast_len(Point p) {
    float x = std::abs(p.x);
    float y = std::abs(p.y);
    if (x < y) std::swap(x, y);
    return x + y * 0.5f;
}

static std::optional<float> treat_as_hairline(const Paint& paint, const Stroke& stroke, Transform ts) {
    if (stroke.width < 0.0f) return std::nullopt;
    if (stroke.width == 0.0f) return 1.0f;
    if (!paint.anti_alias) return std::nullopt;
    ts.tx = 0.0f; ts.ty = 0.0f;
    Point points[2] = {Point::from_xy(stroke.width, 0.0f), Point::from_xy(0.0f, stroke.width)};
    ts.map_points(points, 2);
    float len0 = fast_len(points[0]);
    float len1 = fast_len(points[1]);
    if (len0 <= 1.0f && len1 <= 1.0f) return (len0 + len1) * 0.5f;
    return std::nullopt;
}

void Pixmap::fill_rect(const Rect& rect, const Paint& paint, Transform transform, const Mask* mask) {
    as_mut().fill_rect(rect, paint, transform, mask);
}

void Pixmap::fill_path(const Path& path, const Paint& paint, FillRule fill_rule, Transform transform, const Mask* mask) {
    as_mut().fill_path(path, paint, fill_rule, transform, mask);
}

void Pixmap::stroke_path(const Path& path, const Paint& paint, const Stroke& stroke, Transform transform, const Mask* mask) {
    as_mut().stroke_path(path, paint, stroke, transform, mask);
}

void PixmapMut::fill_rect(const Rect& rect, const Paint& paint, Transform transform, const Mask* mask) {
    if (transform.is_identity()) {
        auto clip = IntSize_to_screen_int_rect(size(), 0, 0);
        std::optional<SubMaskRef> submask;
        if (mask) submask = mask->as_submask();
        auto subpix = as_subpixmap();
        auto blitter = pipeline::RasterPipelineBlitter::new_(paint, submask, &subpix);
        if (!blitter) return;
        if (paint.anti_alias) scan::fill_rect_aa(rect, clip, &*blitter);
        else scan::fill_rect(rect, clip, &*blitter);
    } else {
        auto pb = PathBuilder::from_rect(rect);
        fill_path(pb, paint, FillRule::Winding, transform, mask);
    }
}

void PixmapMut::fill_path(const Path& path, const Paint& paint, FillRule fill_rule, Transform transform, const Mask* mask) {
    if (transform.is_identity()) {
        // This is sort of similar to SkDraw::drawPath

        // Skip empty paths and horizontal/vertical lines.
        auto path_bounds = path.bounds();
        if (path_bounds.width() == 0.0f || path_bounds.height() == 0.0f) return;
        if (is_too_big_for_math(path)) return;

        // TODO: ignore paths outside the pixmap

        auto tiler = DrawTiler::new_(width(), height());
        if (tiler) {
            Path pth = path; // TODO: avoid cloning
            Paint pnt = paint;

            while (auto tile = tiler->next()) {
                auto ts = Transform::from_translate(-(float)tile->x(), -(float)tile->y());
                auto tp = pth.transform(ts);
                if (!tp) return;
                pth = std::move(*tp);
                pnt.shader.transform(ts);

                auto clip_rect = IntSize_to_screen_int_rect(tile->size(), 0, 0);
                auto subpix_opt = subpixmap(tile->to_int_rect());
                if (!subpix_opt) continue;
                auto submask = mask ? mask->submask(tile->to_int_rect()) : std::optional<SubMaskRef>{};
                auto blitter = pipeline::RasterPipelineBlitter::new_(pnt, submask, &*subpix_opt);
                if (!blitter) continue;

                // We're ignoring "errors" here, because `fill_path` will return `None`
                // when rendering a tile that doesn't have a path on it.
                // Which is not an error in this case.
                if (pnt.anti_alias) scan::path_aa::fill_path(pth, fill_rule, clip_rect, &*blitter);
                else scan::path::fill_path(pth, fill_rule, clip_rect, &*blitter);

                auto ts_back = Transform::from_translate((float)tile->x(), (float)tile->y());
                auto tp2 = pth.transform(ts_back);
                if (!tp2) return;
                pth = std::move(*tp2);
                pnt.shader.transform(ts_back);
            }
        } else {
            auto clip_rect = IntSize_to_screen_int_rect(size(), 0, 0);
            std::optional<SubMaskRef> submask;
            if (mask) submask = mask->as_submask();
            auto subpix = as_subpixmap();
            auto blitter = pipeline::RasterPipelineBlitter::new_(paint, submask, &subpix);
            if (!blitter) return;
            if (paint.anti_alias) scan::path_aa::fill_path(path, fill_rule, clip_rect, &*blitter);
            else scan::path::fill_path(path, fill_rule, clip_rect, &*blitter);
        }
    } else {
        auto copy = path;
        auto transformed = copy.transform(transform);
        if (!transformed) return;
        Paint p2 = paint;
        p2.shader.transform(transform);
        fill_path(*transformed, p2, fill_rule, Transform::identity(), mask);
    }
}

static void stroke_hairline(const Path& path, const Paint& paint, LineCap line_cap,
                            std::optional<SubMaskRef> mask, SubPixmapMut* pixmap) {
    auto clip = IntSize_to_screen_int_rect(pixmap->size, 0, 0);
    auto blitter = pipeline::RasterPipelineBlitter::new_(paint, mask, pixmap);
    if (!blitter) return;
    if (paint.anti_alias) scan::hairline_aa::stroke_path(path, line_cap, clip, &*blitter);
    else scan::hairline::stroke_path(path, line_cap, clip, &*blitter);
}

void PixmapMut::stroke_path(const Path& path, const Paint& paint, const Stroke& stroke, Transform transform, const Mask* mask) {
    if (stroke.width < 0.0f) return;

    float res_scale = tiny_skia_path::PathStroker::compute_resolution_scale(transform);
    const Path* path_ptr = &path;
    Path dashed;
    if (stroke.dash) {
        auto dp = path.dash(*stroke.dash, res_scale);
        if (!dp) return;
        dashed = std::move(*dp);
        path_ptr = &dashed;
    }

    if (auto coverage = treat_as_hairline(paint, stroke, transform)) {
        Paint p2 = paint;
        if (*coverage == 1.0f) {
            // No changes to the `paint`.
        } else if (BlendMode_should_pre_scale_coverage(p2.blend_mode)) {
            // This is the old technique, which we preserve for now so
            // we don't change previous results (testing)
            // the new way seems fine, its just (a tiny bit) different.
            int scale = static_cast<int>(*coverage * 256.0f);
            int new_alpha = (255 * scale) >> 8;
            p2.shader.apply_opacity(static_cast<float>(new_alpha) / 255.0f);
        }

        auto tiler = DrawTiler::new_(width(), height());
        if (tiler) {
            Path pth = *path_ptr; // TODO: avoid cloning
            Paint pnt = p2;

            if (!transform.is_identity()) {
                pnt.shader.transform(transform);
                auto tp = pth.transform(transform);
                if (!tp) return;
                pth = std::move(*tp);
            }

            while (auto tile = tiler->next()) {
                auto ts = Transform::from_translate(-(float)tile->x(), -(float)tile->y());
                auto tp = pth.transform(ts);
                if (!tp) return;
                pth = std::move(*tp);
                pnt.shader.transform(ts);

                auto subpix_opt = subpixmap(tile->to_int_rect());
                if (!subpix_opt) continue;
                auto submask = mask ? mask->submask(tile->to_int_rect()) : std::optional<SubMaskRef>{};

                // We're ignoring "errors" here, because `stroke_hairline` will return `None`
                // when rendering a tile that doesn't have a path on it.
                // Which is not an error in this case.
                stroke_hairline(pth, pnt, stroke.line_cap, submask, &*subpix_opt);

                auto ts_back = Transform::from_translate((float)tile->x(), (float)tile->y());
                auto tp2 = pth.transform(ts_back);
                if (!tp2) return;
                pth = std::move(*tp2);
                pnt.shader.transform(ts_back);
            }
        } else {
            std::optional<SubMaskRef> submask;
            if (mask) submask = mask->as_submask();
            auto subpix = as_subpixmap();
            if (!transform.is_identity()) {
                p2.shader.transform(transform);
                auto copy = *path_ptr;
                auto tp = copy.transform(transform);
                if (!tp) return;
                stroke_hairline(*tp, p2, stroke.line_cap, submask, &subpix);
            } else {
                stroke_hairline(*path_ptr, p2, stroke.line_cap, submask, &subpix);
            }
        }
    } else {
        auto stroked = path_ptr->stroke(stroke, res_scale);
        if (!stroked) return;
        fill_path(*stroked, paint, FillRule::Winding, transform, mask);
    }
}

void PixmapMut::draw_pixmap(int32_t x, int32_t y, const PixmapRef& pixmap, const PixmapPaint& paint, Transform transform, const Mask* mask) {
    auto rect = IntRect::from_xywh(x, y, pixmap.width(), pixmap.height());
    if (!rect) return;
    auto r = rect->to_rect();

    auto patt_transform = Transform::from_translate(static_cast<float>(x), static_cast<float>(y));
    Paint p;
    p.shader = Pattern::new_(pixmap, SpreadMode::Pad, paint.quality, paint.opacity, patt_transform);
    p.blend_mode = paint.blend_mode;
    p.anti_alias = false;
    p.force_hq_pipeline = false;

    fill_rect(r, p, transform, mask);
}

void PixmapMut::apply_mask(const Mask& mask) {
    if (size() != mask.size()) return;
    static const uint8_t dummy[4] = {0,0,0,0};
    auto dummy_src = *PixmapRef::from_bytes(dummy, 4, 1, 1);

    pipeline::RasterPipelineBuilder p;
    p.push(pipeline::Stage::LoadMaskU8);
    p.push(pipeline::Stage::LoadDestination);
    p.push(pipeline::Stage::DestinationIn);
    p.push(pipeline::Stage::Store);
    auto rp = p.compile();
    auto rect = IntSize_to_screen_int_rect(size(), 0, 0);
    auto submask = mask.as_submask();
    pipeline::MaskCtx mctx{submask.data, submask.real_width};
    auto subpix = as_subpixmap();
    rp.run(rect, pipeline::AAMaskCtx{}, mctx, dummy_src, &subpix);
}

void Pixmap::draw_pixmap(int32_t x, int32_t y, const PixmapRef& pixmap, const PixmapPaint& paint, Transform transform, const Mask* mask) {
    as_mut().draw_pixmap(x, y, pixmap, paint, transform, mask);
}

void Pixmap::apply_mask(const Mask& mask) {
    as_mut().apply_mask(mask);
}

} // namespace tiny_skia
