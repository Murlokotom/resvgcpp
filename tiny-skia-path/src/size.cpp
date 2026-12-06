// Port of tiny-skia-path/src/size.rs

#include "size.hpp"
#include "rect.hpp"
#include <cmath>
#include <algorithm>

namespace tiny_skia_path {

static IntSize size_scale(IntSize s1, IntSize s2, bool expand) {
    uint32_t rw = static_cast<uint32_t>(std::ceil(static_cast<float>(s2.height()) * static_cast<float>(s1.width()) / static_cast<float>(s1.height())));
    bool with_h = expand ? (rw <= s2.width()) : (rw >= s2.width());
    if (!with_h) {
        return *IntSize::from_wh(rw, s2.height());
    } else {
        uint32_t h = static_cast<uint32_t>(std::ceil(static_cast<float>(s2.width()) * static_cast<float>(s1.height()) / static_cast<float>(s1.width())));
        return *IntSize::from_wh(s2.width(), h);
    }
}

IntSize IntSize::scale_to(IntSize to) const {
    return size_scale(*this, to, false);
}

Size IntSize::to_size() const {
    return *Size::from_wh(static_cast<float>(width()), static_cast<float>(height()));
}

IntRect IntSize::to_int_rect(int32_t x, int32_t y) const {
    return *IntRect::from_xywh(x, y, width(), height());
}

static Size size_scale_f64(Size s1, Size s2, bool expand) {
    float rw = s2.height() * s1.width() / s1.height();
    bool with_h = expand ? (rw <= s2.width()) : (rw >= s2.width());
    if (!with_h) {
        return *Size::from_wh(rw, s2.height());
    } else {
        float h = s2.width() * s1.height() / s1.width();
        return *Size::from_wh(s2.width(), h);
    }
}

Size Size::scale_to(Size to) const { return size_scale_f64(*this, to, false); }
Size Size::expand_to(Size to) const { return size_scale_f64(*this, to, true); }

IntSize Size::to_int_size() const {
    return *IntSize::from_wh(
        std::max(1u, static_cast<uint32_t>(std::round(width()))),
        std::max(1u, static_cast<uint32_t>(std::round(height())))
    );
}

std::optional<Rect> Size::to_rect(float x, float y) const {
    return Rect::from_xywh(x, y, width_nz.get(), height_nz.get());
}

NonZeroRect Size::to_non_zero_rect(float x, float y) const {
    return *NonZeroRect::from_xywh(x, y, width_nz.get(), height_nz.get());
}

} // namespace tiny_skia_path

