// Port of filtra/src/lib.rs (the `Transform` type).
//
// C++ deviation: `Transform` lives in its own header so that `lib.hpp` (which defines the
// generic `apply`) and `plan/planner.hpp` (which reads the transform) can both include it
// without a cycle. The Rust file keeps it in `lib.rs` next to `apply`.

#pragma once

#include "rect.hpp"
#include "../../filtra_types/src/filter.hpp"

namespace filtra {

using filtra_core::IntRect;
namespace types = filtra_types;

/// A scale and translation that maps user space to pixels.
struct Transform {
    /// The horizontal scale.
    float sx = 1.0f;
    /// The vertical scale.
    float sy = 1.0f;
    /// The horizontal translation in pixels.
    float tx = 0.0f;
    /// The vertical translation in pixels.
    float ty = 0.0f;

    /// Creates a transform from its scales and translations.
    static constexpr Transform new_(float sx, float sy, float tx, float ty) {
        return Transform{sx, sy, tx, ty};
    }

    /// The pixels that a user-space `rect` covers.
    IntRect covered_pixels(const types::Rect& rect) const;

    bool operator==(const Transform&) const = default;
};

} // namespace filtra
