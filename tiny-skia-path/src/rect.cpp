// Port of tiny-skia-path/src/rect.rs

#include "rect.hpp"
#include "transform.hpp"
#include <limits>
#include <cmath>
#include <algorithm>

namespace tiny_skia_path {

static std::optional<float> checked_f32_sub(float a, float b) {
    assert(std::isfinite(a));
    assert(std::isfinite(b));
    double n = static_cast<double>(a) - static_cast<double>(b);
    if (n > static_cast<double>(std::numeric_limits<float>::lowest()) && n < static_cast<double>((std::numeric_limits<float>::max)())) {
        return static_cast<float>(n);
    }
    return std::nullopt;
}

// IntRect
std::optional<IntRect> IntRect::from_xywh(int32_t x, int32_t y, uint32_t w, uint32_t h) {
    if (w > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())) return std::nullopt;
    if (h > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())) return std::nullopt;
    int32_t iw = static_cast<int32_t>(w);
    int32_t ih = static_cast<int32_t>(h);
    // x.checked_add(i32::try_from(width).ok()?)?
    if ((iw > 0) && (x > (std::numeric_limits<int32_t>::max)() - iw)) return std::nullopt;
    if ((ih > 0) && (y > (std::numeric_limits<int32_t>::max)() - ih)) return std::nullopt;
    auto wl = LengthU32::new_(w);
    auto hl = LengthU32::new_(h);
    if (!wl || !hl) return std::nullopt;
    return IntRect{x, y, *wl, *hl};
}

std::optional<IntRect> IntRect::from_ltrb(int32_t left, int32_t top, int32_t right, int32_t bottom) {
    if (right < left || bottom < top) return std::nullopt;
    uint32_t w = static_cast<uint32_t>(right - left);
    uint32_t h = static_cast<uint32_t>(bottom - top);
    return from_xywh(left, top, w, h);
}

bool IntRect::contains(const IntRect& other) const {
    return x_val <= other.x_val && y_val <= other.y_val && right() >= other.right() && bottom() >= other.bottom();
}

std::optional<IntRect> IntRect::intersect(const IntRect& other) const {
    int32_t l = std::max(x_val, other.x_val);
    int32_t t = std::max(y_val, other.y_val);
    int32_t r = std::min(right(), other.right());
    int32_t b = std::min(bottom(), other.bottom());
    if (r < l || b < t) return std::nullopt;
    uint32_t w = static_cast<uint32_t>(r - l);
    uint32_t h = static_cast<uint32_t>(b - t);
    return from_xywh(l, t, w, h);
}

std::optional<IntRect> IntRect::inset(int32_t dx, int32_t dy) const {
    return from_ltrb(left() + dx, top() + dy, right() - dx, bottom() - dy);
}

std::optional<IntRect> IntRect::make_outset(int32_t dx, int32_t dy) const {
    int32_t l = (left() < (std::numeric_limits<int32_t>::min)() + dx) ? (std::numeric_limits<int32_t>::min)() : left() - dx;
    int32_t t = (top() < (std::numeric_limits<int32_t>::min)() + dy) ? (std::numeric_limits<int32_t>::min)() : top() - dy;
    int32_t r = (right() > (std::numeric_limits<int32_t>::max)() - dx) ? (std::numeric_limits<int32_t>::max)() : right() + dx;
    int32_t b = (bottom() > (std::numeric_limits<int32_t>::max)() - dy) ? (std::numeric_limits<int32_t>::max)() : bottom() + dy;
    return from_ltrb(l, t, r, b);
}

std::optional<IntRect> IntRect::translate(int32_t tx, int32_t ty) const {
    if ((tx > 0 && x_val > (std::numeric_limits<int32_t>::max)() - tx) || (tx < 0 && x_val < (std::numeric_limits<int32_t>::min)() - tx)) return std::nullopt;
    if ((ty > 0 && y_val > (std::numeric_limits<int32_t>::max)() - ty) || (ty < 0 && y_val < (std::numeric_limits<int32_t>::min)() - ty)) return std::nullopt;
    return from_xywh(x_val + tx, y_val + ty, width(), height());
}

std::optional<IntRect> IntRect::translate_to(int32_t x, int32_t y) const {
    return from_xywh(x, y, width(), height());
}

Rect IntRect::to_rect() const {
    return *Rect::from_ltrb(static_cast<float>(x_val), static_cast<float>(y_val),
                            static_cast<float>(x_val) + static_cast<float>(width_len.get()),
                            static_cast<float>(y_val) + static_cast<float>(height_len.get()));
}

// Rect
std::optional<Rect> Rect::from_ltrb(float left, float top, float right, float bottom) {
    auto l = FiniteF32::new_(left);
    auto t = FiniteF32::new_(top);
    auto r = FiniteF32::new_(right);
    auto b = FiniteF32::new_(bottom);
    if (!l || !t || !r || !b) return std::nullopt;
    if (l->get() <= r->get() && t->get() <= b->get()) {
        if (!checked_f32_sub(r->get(), l->get())) return std::nullopt;
        if (!checked_f32_sub(b->get(), t->get())) return std::nullopt;
        return Rect{*l,*t,*r,*b};
    }
    return std::nullopt;
}

std::optional<Rect> Rect::from_xywh(float x, float y, float w, float h) {
    return from_ltrb(x, y, w + x, h + y);
}

std::optional<IntRect> Rect::round() const {
    int32_t l = SaturateRound::saturate_round(left());
    int32_t t = SaturateRound::saturate_round(top());
    int32_t r = SaturateRound::saturate_round(right());
    int32_t b = SaturateRound::saturate_round(bottom());
    uint32_t w = static_cast<uint32_t>(std::max(1, r - l));
    uint32_t h = static_cast<uint32_t>(std::max(1, b - t));
    return IntRect::from_xywh(l, t, w, h);
}

std::optional<IntRect> Rect::round_out() const {
    int32_t l = SaturateRound::saturate_floor(left());
    int32_t t = SaturateRound::saturate_floor(top());
    int32_t r = SaturateRound::saturate_ceil(right());
    int32_t b = SaturateRound::saturate_ceil(bottom());
    uint32_t w = static_cast<uint32_t>(std::max(1, r - l));
    uint32_t h = static_cast<uint32_t>(std::max(1, b - t));
    return IntRect::from_xywh(l, t, w, h);
}

std::optional<Rect> Rect::intersect(const Rect& other) const {
    float l = std::max(x(), other.x());
    float t = std::max(y(), other.y());
    float r = std::min(right(), other.right());
    float b = std::min(bottom(), other.bottom());
    return from_ltrb(l, t, r, b);
}

std::optional<Rect> Rect::join(const Rect& other) const {
    if (other.is_empty()) return *this;
    if (is_empty()) return other;
    float l = std::min(x(), other.x());
    float t = std::min(y(), other.y());
    float r = std::max(right(), other.right());
    float b = std::max(bottom(), other.bottom());
    return from_ltrb(l, t, r, b);
}

std::optional<Rect> Rect::from_points(const Point* points, size_t count) {
    if (count == 0) return std::nullopt;
    if (count == 1) {
        return from_xywh(points[0].x, points[0].y, 0.0f, 0.0f);
    }
    if (count == 2) {
        float x0 = points[0].x, y0 = points[0].y, x1 = points[1].x, y1 = points[1].y;
        float l = (x0 < x1) ? x0 : x1;
        float r = (x0 < x1) ? x1 : x0;
        float t = (y0 < y1) ? y0 : y1;
        float b = (y0 < y1) ? y1 : y0;
        return from_ltrb(l,t,r,b);
    }

    size_t offset;
    f32x4 minv, maxv;
    if (count & 1) {
        Point pt = points[0];
        minv = f32x4(std::array<float,4>{pt.x, pt.y, pt.x, pt.y});
        maxv = minv;
        offset = 1;
    } else {
        Point pt0 = points[0];
        Point pt1 = points[1];
        minv = f32x4(std::array<float,4>{pt0.x, pt0.y, pt1.x, pt1.y});
        maxv = minv;
        offset = 2;
    }

    f32x4 accum;
    while (offset != count) {
        Point pt0 = points[offset + 0];
        Point pt1 = points[offset + 1];
        f32x4 xy(std::array<float,4>{pt0.x, pt0.y, pt1.x, pt1.y});
        accum = accum * xy;
        minv = minv.min(xy);
        maxv = maxv.max(xy);
        offset += 2;
    }

    f32x4 zero;
    bool all_finite = ((accum * zero) == zero);
    if (all_finite) {
        return from_ltrb(
            std::min(minv[0], minv[2]),
            std::min(minv[1], minv[3]),
            std::max(maxv[0], maxv[2]),
            std::max(maxv[1], maxv[3])
        );
    }
    return std::nullopt;
}

std::optional<Rect> Rect::inset(float dx, float dy) const {
    return from_ltrb(left() + dx, top() + dy, right() - dx, bottom() - dy);
}

std::optional<Rect> Rect::transform(const Transform& ts) const {
    if (ts.is_identity()) return *this;
    if (ts.has_skew()) {
        Point pts[4] = {
            Point::from_xy(left(), top()),
            Point::from_xy(right(), top()),
            Point::from_xy(left(), bottom()),
            Point::from_xy(right(), bottom()),
        };
        ts.map_points(pts, 4);
        return from_points(pts, 4);
    } else {
        Point pts[2] = {Point::from_xy(left(), top()), Point::from_xy(right(), bottom())};
        ts.map_points(pts, 2);
        return from_points(pts, 2);
    }
}

Rect Rect::bbox_transform(const NonZeroRect& bbox) const {
    float x = this->x() * bbox.width() + bbox.x();
    float y = this->y() * bbox.height() + bbox.y();
    float w = width() * bbox.width();
    float h = height() * bbox.height();
    return *from_xywh(x, y, w, h);
}

std::optional<NonZeroRect> Rect::to_non_zero_rect() const {
    return NonZeroRect::from_xywh(x(), y(), width(), height());
}

// NonZeroRect
std::optional<NonZeroRect> NonZeroRect::from_ltrb(float left, float top, float right, float bottom) {
    auto l = FiniteF32::new_(left);
    auto t = FiniteF32::new_(top);
    auto r = FiniteF32::new_(right);
    auto b = FiniteF32::new_(bottom);
    if (!l || !t || !r || !b) return std::nullopt;
    if (l->get() < r->get() && t->get() < b->get()) {
        if (!checked_f32_sub(r->get(), l->get())) return std::nullopt;
        if (!checked_f32_sub(b->get(), t->get())) return std::nullopt;
        return NonZeroRect{*l,*t,*r,*b};
    }
    return std::nullopt;
}

std::optional<NonZeroRect> NonZeroRect::from_xywh(float x, float y, float w, float h) {
    return from_ltrb(x, y, w + x, h + y);
}

Size NonZeroRect::size() const { return *Size::from_wh(width(), height()); }

std::optional<NonZeroRect> NonZeroRect::translate_to(float x, float y) const {
    return from_xywh(x, y, width(), height());
}

std::optional<NonZeroRect> NonZeroRect::transform(const Transform& ts) const {
    if (ts.is_identity()) return *this;
    auto r = to_rect().transform(ts);
    if (!r) return std::nullopt;
    return r->to_non_zero_rect();
}

NonZeroRect NonZeroRect::bbox_transform(const NonZeroRect& bbox) const {
    float x = this->x() * bbox.width() + bbox.x();
    float y = this->y() * bbox.height() + bbox.y();
    float w = width() * bbox.width();
    float h = height() * bbox.height();
    return *from_xywh(x, y, w, h);
}

Rect NonZeroRect::to_rect() const { return *Rect::from_xywh(x(), y(), width(), height()); }

IntRect NonZeroRect::to_int_rect() const {
    return *IntRect::from_xywh(
        static_cast<int32_t>(std::floor(x())),
        static_cast<int32_t>(std::floor(y())),
        std::max(1u, static_cast<uint32_t>(std::ceil(width()))),
        std::max(1u, static_cast<uint32_t>(std::ceil(height())))
    );
}

} // namespace tiny_skia_path

