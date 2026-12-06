// Port of filtra/src/lib.rs
// C++ deviation: the generic `apply<I>` takes a callback instead of a closure, and
// `Transform` lives in `transform.hpp` so the planner can include it without a cycle.

#pragma once

#include "cpu/mod.hpp"
#include "plan/mod.hpp"
#include "plan/planner.hpp"
#include "transform.hpp"
#include "../../filtra_types/src/filter.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace filtra {

/// Applies `filter` to `target` in place, with `transform` mapping user space to its pixels.
///
/// `render_image` receives the content of an `feImage` node, its filter primitive subregion in
/// user space, the rect to render into, and the transparent buffer of that size.
template<typename I, typename RenderImage>
void apply(const types::Filter<I>& filter, cpu::PixmapMut target, cpu::BufferPool& pool,
           const Transform& transform, RenderImage&& render_image) {
    plan::Plan planned = plan::plan(filter, transform, target.bounds());
    const std::vector<types::Rect> subregions = filter.subregions();

    pool.execute(planned, target, [&](size_t node, const IntRect& rect, std::span<uint8_t> data) {
        if (const I* image = std::get_if<I>(&filter.nodes()[node].primitive.v)) {
            render_image(*image, subregions[node], rect, data);
        }
    });
}

} // namespace filtra
