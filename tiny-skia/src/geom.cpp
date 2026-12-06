#include "geom.hpp"

#include <limits>

namespace tiny_skia {

std::optional<ScreenIntRect> ScreenIntRect::from_xywh(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    if (x > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) return std::nullopt;
    if (y > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) return std::nullopt;
    if (width > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) return std::nullopt;
    if (height > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) return std::nullopt;

    uint32_t r;
    if (__builtin_add_overflow(x, width, &r)) return std::nullopt;
    if (__builtin_add_overflow(y, height, &r)) return std::nullopt;

    auto w = LengthU32::new_(width);
    auto h = LengthU32::new_(height);
    if (!w || !h) return std::nullopt;

    return ScreenIntRect{x, y, *w, *h};
}

ScreenIntRect ScreenIntRect::from_xywh_safe(uint32_t x, uint32_t y, LengthU32 width, LengthU32 height) {
    return ScreenIntRect{x, y, width, height};
}

IntSize ScreenIntRect::size() const {
    return *IntSize::from_wh(width(), height());
}

bool ScreenIntRect::contains(const ScreenIntRect& other) const {
    return x_ <= other.x_
        && y_ <= other.y_
        && right() >= other.right()
        && bottom() >= other.bottom();
}

IntRect ScreenIntRect::to_int_rect() const {
    return *IntRect::from_xywh(
        static_cast<int32_t>(x_),
        static_cast<int32_t>(y_),
        width(),
        height()
    );
}

Rect ScreenIntRect::to_rect() const {
    return *Rect::from_ltrb(
        static_cast<float>(x_),
        static_cast<float>(y_),
        static_cast<float>(x_) + static_cast<float>(width()),
        static_cast<float>(y_) + static_cast<float>(height())
    );
}

ScreenIntRect IntSize_to_screen_int_rect(const IntSize& size, uint32_t x, uint32_t y) {
    return *ScreenIntRect::from_xywh(x, y, size.width(), size.height());
}

std::optional<ScreenIntRect> IntRect_to_screen_int_rect(const IntRect& rect) {
    if (rect.x() < 0 || rect.y() < 0) return std::nullopt;
    return ScreenIntRect::from_xywh(static_cast<uint32_t>(rect.x()), static_cast<uint32_t>(rect.y()), rect.width(), rect.height());
}

} // namespace tiny_skia
