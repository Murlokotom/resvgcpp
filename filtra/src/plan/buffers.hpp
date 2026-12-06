// Port of filtra/src/plan/buffers.rs
// C++ deviation: `assert!` panics become `assert()`, and `Vec<Option<usize>>`
// stays a `std::vector<std::optional<size_t>>`.

#pragma once

#include "mod.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace filtra::plan {

/// The buffers that hold the images of a list of steps.
struct Buffers {
    /// The number of buffers.
    size_t count = 0;
    /// The buffer of each image that a step writes, indexed by `ImageId`.
    std::vector<std::optional<size_t>> images;
};

/// Assigns the images of `steps`, which cover `rects`, to as few buffers as possible.
Buffers assign_buffers(const std::vector<Step>& steps, const std::vector<IntRect>& rects,
                       ImageId output);

} // namespace filtra::plan
