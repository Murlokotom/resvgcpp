// Port of filtra_kernels/src/pixmap.rs (implementations declared in pixmap.hpp).

#include "pixmap.hpp"

#include <algorithm>
#include <cassert>

namespace filtra_kernels {

namespace {

void check_len(size_t len, uint32_t width, uint32_t height) {
    assert(len == pixmap_len(width, height) && "the data length doesn't match the size");
    (void)len;
    (void)width;
    (void)height;
}

} // namespace

Source Source::new_(std::span<const uint8_t> data, uint32_t width, uint32_t height, int32_t x, int32_t y) {
    check_len(data.size(), width, height);
    return Source{data.data(), Layout::new_(width, height, x, y)};
}

std::optional<std::span<const uint8_t>> Source::row(int32_t y, int32_t x0, int32_t x1) const {
    const IntRect r = layout.rect;
    const bool covered = r.y0 <= y && y < r.y1 && x0 >= r.x0 && x1 <= r.x1 && x0 < x1;

    if (!covered) {
        return std::nullopt;
    }

    const size_t start = layout.index(x0, y);
    return std::span<const uint8_t>(data + start, static_cast<size_t>(x1 - x0) * 4);
}

void Source::copy_row(int64_t y, int64_t x0, std::span<uint8_t> out) const {
    const IntRect r = layout.rect;
    const int64_t x1 = x0 + static_cast<int64_t>(out.size() / 4);
    const int64_t from = std::min(std::max(x0, static_cast<int64_t>(r.x0)), x1);
    const int64_t to = std::max(std::min(x1, static_cast<int64_t>(r.x1)), from);
    const size_t start = static_cast<size_t>(from - x0) * 4;
    const size_t stop = static_cast<size_t>(to - x0) * 4;

    std::optional<std::span<const uint8_t>> row_bytes;
    if (y >= std::numeric_limits<int32_t>::min() && y <= std::numeric_limits<int32_t>::max()) {
        row_bytes = row(static_cast<int32_t>(y), static_cast<int32_t>(from),
                        static_cast<int32_t>(to));
    }

    std::fill(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(start), uint8_t{0});

    if (row_bytes.has_value()) {
        std::memcpy(out.data() + start, row_bytes->data(), stop - start);
    } else {
        std::fill(out.begin() + static_cast<std::ptrdiff_t>(start),
                  out.begin() + static_cast<std::ptrdiff_t>(stop), uint8_t{0});
    }

    std::fill(out.begin() + static_cast<std::ptrdiff_t>(stop), out.end(), uint8_t{0});
}

std::optional<std::span<const uint8_t>> Source::pixel(int32_t x, int32_t y) const {
    const IntRect r = layout.rect;
    const bool covered = r.x0 <= x && x < r.x1 && r.y0 <= y && y < r.y1;

    if (!covered) {
        return std::nullopt;
    }

    const size_t start = layout.index(x, y);
    return std::span<const uint8_t>(data + start, 4);
}

Target Target::new_(std::span<uint8_t> data, uint32_t width, uint32_t height, int32_t x, int32_t y) {
    check_len(data.size(), width, height);
    return Target{data.data(), Layout::new_(width, height, x, y)};
}

void Target::repeat_rows(size_t period) {
    const auto [rows, start] = layout.rows();
    const size_t width = static_cast<size_t>(layout.rect.width()) * 4;

    for (size_t row = period; row < rows; row += 1) {
        const size_t from = start + (row - period) * layout.stride_;
        std::memmove(data + start + row * layout.stride_, data + from, width);
    }
}

} // namespace filtra_kernels
