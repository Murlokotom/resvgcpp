// Port of resvg/crates/resvg/src/clip.rs

#include "resvg/src/clip.hpp"

#include "tiny-skia/src/mask.hpp"
#include "shaders/pattern.hpp"
#include "resvg/src/path.hpp"
#include "tree/text.hpp"

namespace resvg::clip {

namespace {

void draw_children(const usvg::Group& parent, tiny_skia::BlendMode mode,
                   tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap);

// Port of clip.rs clip_group.
bool clip_group(const usvg::Group& children, const usvg::ClipPath& clip,
                tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    auto clip_pixmap = tiny_skia::Pixmap::new_(pixmap.width(), pixmap.height());
    if (!clip_pixmap) return false;

    tiny_skia::PixmapMut clip_mut = clip_pixmap->as_mut();
    draw_children(children, tiny_skia::BlendMode::SourceOver, transform, clip_mut);
    apply(clip, transform, *clip_pixmap);

    tiny_skia::PixmapPaint paint;
    paint.blend_mode = tiny_skia::BlendMode::Xor;
    pixmap.draw_pixmap(0, 0, clip_pixmap->as_ref(), paint, tiny_skia::Transform::identity(), nullptr);

    return true;
}

void draw_children(const usvg::Group& parent, tiny_skia::BlendMode mode,
                   tiny_skia::Transform transform, tiny_skia::PixmapMut& pixmap) {
    for (const auto& child : parent.children) {
        if (auto* path = std::get_if<std::shared_ptr<usvg::Path>>(&child.v)) {
            if (!(*path)->visible) {
                continue;
            }

            // We could use any values here. They will not be used anyway.
            Context ctx{
                *tiny_skia_path::IntRect::from_xywh(0, 0, 1, 1),
                *tiny_skia_path::IntRect::from_xywh(0, 0, 1, 1),
            };

            path::fill_path(**path, mode, ctx, transform, pixmap);
        } else if (auto* group = std::get_if<std::shared_ptr<usvg::Group>>(&child.v)) {
            tiny_skia::Transform child_ts = transform.pre_concat((*group)->transform);

            if ((*group)->clip_path) {
                // If a `clipPath` child also has a `clip-path`
                // then we should render this child on a new canvas,
                // clip it, and only then draw it to the `clipPath`.
                clip_group(**group, *(*group)->clip_path, child_ts, pixmap);
            } else {
                draw_children(**group, mode, child_ts, pixmap);
            }
        } else if (auto* text = std::get_if<std::shared_ptr<usvg::Text>>(&child.v)) {
            // Rust: `draw_children(text.flattened(), mode, transform, pixmap)`.
            draw_children(*(*text)->flattened, mode, transform, pixmap);
        }
        // Image nodes are ignored (Rust `_ => {}`).
    }
}

} // namespace

void apply(const usvg::ClipPath& clip, tiny_skia::Transform transform, tiny_skia::Pixmap& pixmap) {
    auto clip_pixmap = tiny_skia::Pixmap::new_(pixmap.width(), pixmap.height());
    if (!clip_pixmap) return;
    clip_pixmap->fill(tiny_skia::Color::BLACK);

    tiny_skia::PixmapMut clip_mut = clip_pixmap->as_mut();
    draw_children(*clip.root, tiny_skia::BlendMode::Clear,
                  transform.pre_concat(clip.transform), clip_mut);

    if (clip.clip_path) {
        // Port of clip.rs apply: the linked clip is applied to the destination
        // pixmap (`pixmap`), not to the local clip pixmap, so the outer mask
        // intersects with the already-applied inner clip.
        apply(*clip.clip_path, transform, pixmap);
    }

    tiny_skia::Mask mask = tiny_skia::Mask::from_pixmap(clip_pixmap->as_ref(), tiny_skia::MaskType::Alpha);
    mask.invert();
    pixmap.apply_mask(mask);
}

} // namespace resvg::clip
