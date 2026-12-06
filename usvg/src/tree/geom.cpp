// Port of usvg/src/tree/geom.rs

#include "geom.hpp"
#include <algorithm>
#include <cmath>

namespace usvg {

using tiny_skia_path::Transform;
using tiny_skia_path::Size;
using tiny_skia_path::Rect;
using tiny_skia_path::NonZeroRect;

Transform ViewBox::to_transform(const Size& img_size) const {
    auto vr = rect;

    float sx = img_size.width() / vr.width();
    float sy = img_size.height() / vr.height();

    if (aspect.align != svgtypes::Align::None) {
        float s = aspect.slice ? (sx < sy ? sy : sx) : (sx > sy ? sy : sx);
        sx = s; sy = s;
    }

    float x = -vr.x() * sx;
    float y = -vr.y() * sy;
    float w = img_size.width() - vr.width() * sx;
    float h = img_size.height() - vr.height() * sy;

    auto [tx, ty] = aligned_pos(aspect.align, x, y, w, h);
    return Transform::from_row(sx, 0.0f, 0.0f, sy, tx, ty);
}

BBox::BBox(const Rect& r) : left(r.left()), top(r.top()), right(r.right()), bottom(r.bottom()) {}
BBox::BBox(const NonZeroRect& r) : left(r.left()), top(r.top()), right(r.right()), bottom(r.bottom()) {}

bool BBox::is_default() const {
    return left == 3.402823466e+38F && top == 3.402823466e+38F &&
           right == -3.402823466e+38F && bottom == -3.402823466e+38F;
}

BBox BBox::expand(const BBox& r) const {
    BBox out = *this;
    out.left = std::min(out.left, r.left);
    out.top = std::min(out.top, r.top);
    out.right = std::max(out.right, r.right);
    out.bottom = std::max(out.bottom, r.bottom);
    return out;
}
BBox BBox::expand(const Rect& r) const { return expand(BBox(r)); }
BBox BBox::expand(const NonZeroRect& r) const { return expand(BBox(r)); }

std::optional<Rect> BBox::to_rect() const {
    if (!is_default()) return Rect::from_ltrb(left, top, right, bottom);
    return std::nullopt;
}
std::optional<NonZeroRect> BBox::to_non_zero_rect() const {
    if (!is_default()) return NonZeroRect::from_ltrb(left, top, right, bottom);
    return std::nullopt;
}

std::pair<float,float> aligned_pos(svgtypes::Align align, float x, float y, float w, float h) {
    using A = svgtypes::Align;
    switch (align) {
        case A::None: return {x, y};
        case A::XMinYMin: return {x, y};
        case A::XMidYMin: return {x + w/2.f, y};
        case A::XMaxYMin: return {x + w, y};
        case A::XMinYMid: return {x, y + h/2.f};
        case A::XMidYMid: return {x + w/2.f, y + h/2.f};
        case A::XMaxYMid: return {x + w, y + h/2.f};
        case A::XMinYMax: return {x, y + h};
        case A::XMidYMax: return {x + w/2.f, y + h};
        case A::XMaxYMax: return {x + w, y + h};
    }
    return {x, y};
}

} // namespace usvg
