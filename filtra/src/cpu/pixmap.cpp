// Port of filtra/src/cpu/pixmap.rs (declarations in pixmap.hpp).

#include "pixmap.hpp"

#include <cassert>

namespace filtra::cpu {

PixmapMut PixmapMut::from_data(std::span<uint8_t> data, uint32_t width, uint32_t height) {
    // Port of `from_data`'s checked multiply: an overflowing size is a caller
    // bug and must fail the assertion rather than wrap to a small length.
    const size_t w = size_t(width);
    const size_t h = size_t(height);
    const bool has_pixels = h == 0 || w <= SIZE_MAX / h;
    const size_t pixels = has_pixels ? w * h : 0;
    const bool has_bytes = !has_pixels || pixels <= SIZE_MAX / 4;
    [[maybe_unused]] const size_t len = has_bytes ? pixels * 4 : SIZE_MAX;

    assert(data.size() == len && "the data length doesn't match the size");

    return PixmapMut{width, height, data};
}

IntRect PixmapMut::bounds() const {
    constexpr uint32_t MAX = 2147483647u;

    return IntRect::new_(0, 0, static_cast<int32_t>(width_ < MAX ? width_ : MAX),
                         static_cast<int32_t>(height_ < MAX ? height_ : MAX));
}

filtra_kernels::Source PixmapMut::source() const {
    return filtra_kernels::Source::new_(data_, width_, height_, 0, 0);
}

filtra_kernels::Target PixmapMut::target() {
    return filtra_kernels::Target::new_(data_, width_, height_, 0, 0);
}

} // namespace filtra::cpu
