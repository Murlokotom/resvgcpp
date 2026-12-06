// Port of tiny-skia/src/geom.rs

#pragma once

#include <cstdint>
#include <optional>

#include "lib.hpp"
#include "rect.hpp"
#include "size.hpp"

namespace tiny_skia {

struct ScreenIntRect {
    uint32_t x_ = 0;
    uint32_t y_ = 0;
    LengthU32 width_ = *LengthU32::new_(1);
    LengthU32 height_ = *LengthU32::new_(1);

    static std::optional<ScreenIntRect> from_xywh(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
    static ScreenIntRect from_xywh_safe(uint32_t x, uint32_t y, LengthU32 width, LengthU32 height);

    uint32_t x() const { return x_; }
    uint32_t y() const { return y_; }
    uint32_t width() const { return width_.get(); }
    uint32_t height() const { return height_.get(); }
    LengthU32 width_safe() const { return width_; }

    uint32_t left() const { return x_; }
    uint32_t top() const { return y_; }
    uint32_t right() const { return x_ + width_.get(); }
    uint32_t bottom() const { return y_ + height_.get(); }

    IntSize size() const;
    bool contains(const ScreenIntRect& other) const;
    IntRect to_int_rect() const;
    Rect to_rect() const;

    bool operator==(const ScreenIntRect&) const = default;
};

// IntSizeExt / IntRectExt equivalents
ScreenIntRect IntSize_to_screen_int_rect(const IntSize& size, uint32_t x, uint32_t y);
std::optional<ScreenIntRect> IntRect_to_screen_int_rect(const IntRect& rect);

} // namespace tiny_skia
