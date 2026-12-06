// Port of filtra/src/cpu/pixmap.rs (declarations in pixmap.hpp).

#include "pixmap.hpp"

#include <cassert>

namespace filtra::cpu {

PixmapMut PixmapMut::from_data(std::span<uint8_t> data, uint32_t width, uint32_t height) {
    const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height);

    assert(data.size() == pixels * 4 && "the data length doesn't match the size");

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
