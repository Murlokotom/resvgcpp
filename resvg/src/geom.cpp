// Port of resvg/crates/resvg/src/geom.rs
//
// One function: clamp a rectangle to a bounding box. `tiny_skia::IntRect` already
// has `intersect`, which does the same clamping, but upstream gives it a name of
// its own and calls it where a *layer* is fitted into the canvas, so the port
// keeps the module rather than folding the call into `render.cpp`. The rules for
// this port are one Rust file to one C++ module, and an inlined call is how a
// file quietly stops existing.

#include "resvg/src/geom.hpp"

namespace resvg {

namespace geom {

std::optional<tiny_skia_path::IntRect> fit_to_rect(const tiny_skia_path::IntRect& r,
                                                  const tiny_skia_path::IntRect& bounds) {
    // Written out as upstream does, rather than delegating to `intersect`, so
    // the clamping order (left, top, right, bottom) is visible and any future
    // divergence from `IntRect::intersect` shows up here.
    int32_t left = r.left();
    if (left < bounds.left()) left = bounds.left();

    int32_t top = r.top();
    if (top < bounds.top()) top = bounds.top();

    int32_t right = r.right();
    if (right > bounds.right()) right = bounds.right();

    int32_t bottom = r.bottom();
    if (bottom > bounds.bottom()) bottom = bounds.bottom();

    return tiny_skia_path::IntRect::from_ltrb(left, top, right, bottom);
}

} // namespace geom

} // namespace resvg
