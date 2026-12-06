// Port of resvg/crates/resvg/src/filter.rs

#include "resvg/src/filter.hpp"

#include "resvg/src/render.hpp"

#include "usvg/src/tree/filter.hpp"
#include "../../filtra/src/lib.hpp"

#include <span>

namespace resvg::filter {

namespace {

// Port of resvg/src/filter.rs render_image.
void render_image(const usvg::Group& root, filtra_types::Rect subregion,
                  const filtra::Transform& transform, const filtra::IntRect& rect,
                  std::span<uint8_t> data) {
    const uint32_t width = rect.width();
    const uint32_t height = rect.height();

    std::optional<tiny_skia::PixmapMut> target = tiny_skia::PixmapMut::from_bytes(
        data.data(), data.size(), width, height);
    if (!target) return;

    // usvg places the content relative to the top-left corner of the subregion.
    const tiny_skia::Transform ts = tiny_skia::Transform::from_row(
        transform.sx, 0.0f, 0.0f, transform.sy,
        subregion.x * transform.sx + transform.tx - static_cast<float>(rect.x0),
        subregion.y * transform.sy + transform.ty - static_cast<float>(rect.y0));

    const std::optional<tiny_skia::IntRect> bbox = tiny_skia::IntRect::from_xywh(0, 0, width, height);
    if (!bbox) return;

    const Context ctx{*bbox, *bbox};

    render_nodes(root, ctx, ts, *target);
}

} // namespace

void apply(const usvg::Filter& filter, tiny_skia::Transform ts, tiny_skia::Pixmap& source) {
    const auto [sx, sy] = ts.get_scale();
    const filtra::Transform transform = filtra::Transform::new_(sx, sy, ts.tx, ts.ty);

    const uint32_t width = source.width();
    const uint32_t height = source.height();
    const size_t len = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    const filtra::cpu::PixmapMut pixmap = filtra::cpu::PixmapMut::from_data(
        std::span<uint8_t>(source.data_mut(), len), width, height);

    filtra::cpu::BufferPool pool = filtra::cpu::BufferPool::new_(0);

    filtra::apply(*filter.filter, pixmap, pool, transform,
                  [&](const usvg::Group& root, filtra_types::Rect subregion,
                      const filtra::IntRect& rect, std::span<uint8_t> data) {
                      render_image(root, subregion, transform, rect, data);
                  });
}

} // namespace resvg::filter
