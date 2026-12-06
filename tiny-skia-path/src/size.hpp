// Port of tiny-skia-path/src/size.rs

#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <cmath>
#include <algorithm>
#include "floating_point.hpp"
#include "lib.hpp"

namespace tiny_skia_path {

struct IntRect;
struct Rect;
struct NonZeroRect;

struct IntSize {
    LengthU32 width_len;
    LengthU32 height_len;

    static std::optional<IntSize> from_wh(uint32_t w, uint32_t h) {
        auto wl = LengthU32::new_(w);
        auto hl = LengthU32::new_(h);
        if (!wl || !hl) return std::nullopt;
        return IntSize{*wl, *hl};
    }
    static IntSize from_wh_safe(LengthU32 w, LengthU32 h) { return IntSize{w, h}; }

    uint32_t width() const { return width_len.get(); }
    uint32_t height() const { return height_len.get(); }
    std::pair<uint32_t,uint32_t> dimensions() const { return {width(), height()}; }

    std::optional<IntSize> scale_by(float factor) const {
        return from_wh(static_cast<uint32_t>(std::round(static_cast<float>(width()) * factor)),
                       static_cast<uint32_t>(std::round(static_cast<float>(height()) * factor)));
    }

    std::optional<IntSize> scale_to_width(uint32_t new_width) const {
        float new_height = std::ceil(static_cast<float>(new_width) * static_cast<float>(height()) / static_cast<float>(width()));
        return from_wh(new_width, static_cast<uint32_t>(new_height));
    }

    std::optional<IntSize> scale_to_height(uint32_t new_height) const {
        float new_width = std::ceil(static_cast<float>(new_height) * static_cast<float>(width()) / static_cast<float>(height()));
        return from_wh(static_cast<uint32_t>(new_width), new_height);
    }

    IntSize scale_to(IntSize to) const;
    struct Size to_size() const;
    IntRect to_int_rect(int32_t x, int32_t y) const;

    bool operator==(const IntSize&) const = default;
};

struct Size {
    NonZeroPositiveF32 width_nz;
    NonZeroPositiveF32 height_nz;

    static std::optional<Size> from_wh(float w, float h) {
        auto wn = NonZeroPositiveF32::new_(w);
        auto hn = NonZeroPositiveF32::new_(h);
        if (!wn || !hn) return std::nullopt;
        return Size{*wn, *hn};
    }

    float width() const { return width_nz.get(); }
    float height() const { return height_nz.get(); }

    std::optional<Size> scale_by(float factor) const { return from_wh(width() * factor, height() * factor); }
    std::optional<Size> scale_to_width(float new_width) const {
        float new_height = new_width * height() / width();
        return from_wh(new_width, new_height);
    }
    std::optional<Size> scale_to_height(float new_height) const {
        float new_width = new_height * width() / height();
        return from_wh(new_width, new_height);
    }

    Size scale_to(Size to) const;
    Size expand_to(Size to) const;
    IntSize to_int_size() const;
    std::optional<Rect> to_rect(float x, float y) const;
    NonZeroRect to_non_zero_rect(float x, float y) const;

    bool operator==(const Size&) const = default;
};

} // namespace tiny_skia_path
