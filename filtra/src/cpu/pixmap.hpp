// Port of filtra/src/cpu/pixmap.rs
// C++ deviation: the borrow of Rust's `&mut [u8]` becomes a `uint8_t*` plus length,
// and panics become `assert()`.

#pragma once

#include "../../../filtra_core/src/rect.hpp"
#include "../../../filtra_kernels/src/pixmap.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace filtra::cpu {

using filtra_core::IntRect;

/// Premultiplied RGBA8 pixels borrowed from elsewhere, stored row by row.
struct PixmapMut {
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    std::span<uint8_t> data_;

    /// Borrows premultiplied RGBA8 data as a pixmap.
    ///
    /// Panics if its length doesn't match.
    static PixmapMut from_data(std::span<uint8_t> data, uint32_t width, uint32_t height);

    /// The pixels the pixmap covers, from `(0, 0)`.
    IntRect bounds() const;

    /// The pixmap as a kernel source.
    filtra_kernels::Source source() const;

    /// The pixmap as a kernel target.
    filtra_kernels::Target target();

    bool operator==(const PixmapMut&) const = default;
};

} // namespace filtra::cpu
