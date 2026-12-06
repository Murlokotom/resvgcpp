// Port of filtra_core/src/rect.rs

#pragma once

#include <algorithm>
#include <cstdint>

namespace filtra_core {

/// A rectangle of whole pixels, from `(x0, y0)` inclusive to `(x1, y1)` exclusive.
struct IntRect {
    /// The left edge.
    int32_t x0 = 0;
    /// The top edge.
    int32_t y0 = 0;
    /// The right edge.
    int32_t x1 = 0;
    /// The bottom edge.
    int32_t y1 = 0;

    /// Creates a rectangle from its edges.
    static constexpr IntRect new_(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
        return {x0, y0, x1, y1};
    }

    /// The width, or 0 if the rectangle is empty.
    uint32_t width() const {
        int64_t w = static_cast<int64_t>(x1) - static_cast<int64_t>(x0);
        return static_cast<uint32_t>(std::clamp<int64_t>(w, 0, INT64_C(4294967295)));
    }

    /// The height, or 0 if the rectangle is empty.
    uint32_t height() const {
        int64_t h = static_cast<int64_t>(y1) - static_cast<int64_t>(y0);
        return static_cast<uint32_t>(std::clamp<int64_t>(h, 0, INT64_C(4294967295)));
    }

    /// Whether the rectangle contains no pixels.
    bool is_empty() const { return x0 >= x1 || y0 >= y1; }

    /// The pixels in both rectangles.
    IntRect intersect(const IntRect& other) const {
        return new_(std::max(x0, other.x0), std::max(y0, other.y0),
                    std::min(x1, other.x1), std::min(y1, other.y1));
    }

    bool operator==(const IntRect&) const = default;
};

} // namespace filtra_core
