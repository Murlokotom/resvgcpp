// Port of filtra/src/cpu/mod.rs
// C++ deviation: `core::cmp::Reverse` sorting becomes a reversed comparator, and the
// `Debug` impl is dropped (no Rust-style formatting in the port).

#pragma once

#include "../plan/mod.hpp"
#include "pixmap.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace filtra::cpu {

/// Reusable memory for the intermediate images of `apply`.
struct BufferPool {
    std::vector<std::vector<uint8_t>> buffers;
    size_t max_buffers = 0;

    /// Creates an empty pool that keeps up to `max_buffers` buffers between calls.
    static BufferPool new_(size_t max_buffers) { return BufferPool{{}, max_buffers}; }

    /// The number of bytes held.
    size_t memory() const;

    /// Frees buffers, largest first, until at most `bytes` are held.
    void shrink_to(size_t bytes);

    /// Executes `plan` on `pixmap`, calling `render_image` for each `feImage` node it needs.
    void execute(const plan::Plan& plan, PixmapMut pixmap,
                 std::function<void(size_t, const plan::IntRect&, std::span<uint8_t>)> render_image);

    /// Takes `count` buffers out of the pool, growing it if needed.
    std::vector<std::vector<uint8_t>> take(size_t count);

    /// Returns buffers to the pool, keeping the largest `max_buffers` non-empty ones.
    void keep(std::vector<std::vector<uint8_t>> buffers);
};

} // namespace filtra::cpu
