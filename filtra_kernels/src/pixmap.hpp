// Port of filtra_kernels/src/pixmap.rs
// C++ deviation: slices become `std::span<uint8_t>`, and the row iterator
// (`rows_mut`) becomes an object with `next()` that returns a `RowMut`.

#pragma once

#include "../../filtra_core/src/rect.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>

namespace filtra_kernels {

using filtra_core::IntRect;

/// The stride of a row of `width` pixels, never zero.
inline size_t stride(uint32_t width) {
    const size_t s = static_cast<size_t>(width) * 4;
    return s == 0 ? 1 : s;
}

/// The number of bytes of a `width` by `height` pixmap.
inline size_t pixmap_len(uint32_t width, uint32_t height) {
    return static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
}

/// The rectangle that `(x, y, width, height)` covers, clamped to `i32`.
inline IntRect extent(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    const auto end = [](int32_t start, uint32_t len) {
        const int64_t v = static_cast<int64_t>(start) + static_cast<int64_t>(len);
        return static_cast<int32_t>(v < std::numeric_limits<int32_t>::max() ? v
                                                                           : std::numeric_limits<int32_t>::max());
    };

    return IntRect::new_(x, y, end(x, width), end(y, height));
}

struct Layout {
    size_t stride_ = 0;
    int32_t origin_x = 0;
    int32_t origin_y = 0;
    IntRect rect{};

    static Layout new_(uint32_t width, uint32_t height, int32_t x, int32_t y) {
        return Layout{stride(width), x, y, extent(x, y, width, height)};
    }

    Layout clip(const IntRect& other) const {
        Layout r = *this;
        r.rect = rect.intersect(other);
        return r;
    }

    size_t index(int32_t x, int32_t y) const {
        return static_cast<size_t>(y - origin_y) * stride_ +
               static_cast<size_t>(x - origin_x) * 4;
    }

    /// The number of rows and the byte offset of the first pixel.
    std::pair<size_t, size_t> rows() const {
        if (rect.is_empty()) {
            return {0, 0};
        }

        return {rect.height(), index(rect.x0, rect.y0)};
    }
};

/// A placed pixmap that a kernel reads. Pixels outside of it are transparent black.
struct Source {
    const uint8_t* data = nullptr;
    Layout layout{};

    /// Places premultiplied RGBA8 data with its top-left pixel at `(x, y)`.
    static Source new_(std::span<const uint8_t> data, uint32_t width, uint32_t height, int32_t x,
                       int32_t y);

    /// The pixels the pixmap covers.
    IntRect rect() const { return layout.rect; }

    /// The part of the pixmap within `rect`.
    Source clip(const IntRect& rect) const { return Source{data, layout.clip(rect)}; }

    /// The row `y` from `x0` to `x1`, if the pixmap covers it whole.
    std::optional<std::span<const uint8_t>> row(int32_t y, int32_t x0, int32_t x1) const;

    /// `row`, or nothing when the pixmap does not cover it.
    std::span<const uint8_t> row_or_empty(int32_t y, int32_t x0, int32_t x1) const {
        const auto found = row(y, x0, x1);
        return found.has_value() ? *found : std::span<const uint8_t>{};
    }

    /// Writes the pixels of row `y` from `x0` into `out`, transparent outside the pixmap.
    void copy_row(int64_t y, int64_t x0, std::span<uint8_t> out) const;

    /// The pixel at `(x, y)`, if the pixmap covers it.
    std::optional<std::span<const uint8_t>> pixel(int32_t x, int32_t y) const;
};

/// One row of a target: its y coordinate and its pixels.
struct RowMut {
    int32_t y = 0;
    std::span<uint8_t> bytes;
};

/// The rows of a target, top to bottom.
class RowsMut {
public:
    RowsMut(uint8_t* data, size_t stride_, size_t width, size_t count, int32_t y0)
        : data_(data), stride_(stride_), width_(width), count_(count), y0_(y0) {}

    std::optional<RowMut> next() {
        if (index_ >= count_) {
            return std::nullopt;
        }

        RowMut row{y0_ + static_cast<int32_t>(index_),
                   std::span<uint8_t>(data_ + index_ * stride_, width_)};
        index_ += 1;
        return row;
    }

private:
    uint8_t* data_;
    size_t stride_;
    size_t width_;
    size_t count_;
    int32_t y0_;
    size_t index_ = 0;
};

/// A placed pixmap that a kernel writes completely.
struct Target {
    uint8_t* data = nullptr;
    Layout layout{};

    /// Places premultiplied RGBA8 data with its top-left pixel at `(x, y)`.
    static Target new_(std::span<uint8_t> data, uint32_t width, uint32_t height, int32_t x, int32_t y);

    /// The pixels the pixmap covers.
    IntRect rect() const { return layout.rect; }

    /// The part of the pixmap within `rect`.
    Target clip(const IntRect& rect) const { return Target{data, layout.clip(rect)}; }

    /// The rows of the rectangle, top to bottom.
    RowsMut rows_mut() {
        const auto [rows, start] = layout.rows();
        return RowsMut(data + start, layout.stride_, static_cast<size_t>(layout.rect.width()) * 4,
                       rows, layout.rect.y0);
    }

    /// Copies the first `period` rows over the rows below them.
    void repeat_rows(size_t period);
};

/// Calls `f(y, x0, x1, row)` for every segment of every row of `dst` that the inputs cover.
template<typename F>
void for_each_segment(const Target& dst, std::span<const IntRect> rects, F&& f) {
    const IntRect rect = dst.rect();
    Target target = dst;
    RowsMut rows = target.rows_mut();

    while (auto row = rows.next()) {
        int32_t x = rect.x0;

        while (x < rect.x1) {
            int32_t end = rect.x1;

            for (const IntRect& other : rects) {
                if (other.is_empty()) {
                    continue;
                }

                for (const int32_t edge : {other.x0, other.x1}) {
                    if (edge > x && edge < end) {
                        end = edge;
                    }
                }
            }

            const size_t from = static_cast<size_t>(x - rect.x0) * 4;
            const size_t to = static_cast<size_t>(end - rect.x0) * 4;
            f(row->y, x, end, row->bytes.subspan(from, to - from));
            x = end;
        }
    }
}

} // namespace filtra_kernels