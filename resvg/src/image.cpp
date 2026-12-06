// Port of resvg/crates/resvg/src/image.rs

#include "resvg/src/image.hpp"

#include <cstring>

#include "painter.hpp"
#include "resvg/src/render.hpp"
#include "shaders/pattern.hpp"
#include "tiny-skia/src/color.hpp"
#include "tiny-skia/src/pixmap.hpp"

#include "stb_image.h"

#include "decoder.hpp"

namespace resvg::image {

namespace {

// Port of image.rs raster_images::rgb_to_pixmap.
// (Rust uses this for alpha-less WebP; stb always returns RGBA, so it is kept
// for fidelity with the Rust source and referenced by the WebP note below.)
[[maybe_unused]] void rgb_to_pixmap(const uint8_t* data, size_t len, tiny_skia::Pixmap& pixmap) {
    uint8_t* dst = pixmap.data_mut();
    size_t i = 0;
    for (size_t s = 0; s + 2 < len; s += 3) {
        dst[i + 0] = data[s + 0];
        dst[i + 1] = data[s + 1];
        dst[i + 2] = data[s + 2];
        dst[i + 3] = tiny_skia::ALPHA_U8_OPAQUE;
        i += tiny_skia::BYTES_PER_PIXEL;
    }
}

// Port of image.rs raster_images::rgba_to_pixmap (premultiplies).
void rgba_to_pixmap(const uint8_t* data, size_t len, tiny_skia::Pixmap& pixmap) {
    uint8_t* dst = pixmap.data_mut();
    size_t i = 0;
    for (size_t s = 0; s + 3 < len; s += 4) {
        double a = static_cast<double>(data[s + 3]) / 255.0;
        dst[i + 0] = static_cast<uint8_t>(static_cast<double>(data[s + 0]) * a + 0.5);
        dst[i + 1] = static_cast<uint8_t>(static_cast<double>(data[s + 1]) * a + 0.5);
        dst[i + 2] = static_cast<uint8_t>(static_cast<double>(data[s + 2]) * a + 0.5);
        dst[i + 3] = data[s + 3];
        i += tiny_skia::BYTES_PER_PIXEL;
    }
}

// Port of image.rs `decode_jpeg` (zune-jpeg). JPEG goes through the ported
// decoder so the output is byte-identical to the Rust baseline; PNG and GIF keep
// using stb_image, which already matched.
std::optional<std::vector<uint8_t>> decode_jpeg_rgba(const std::vector<uint8_t>& data) {
    zune_jpeg::JpegDecoder decoder(data.data(), data.size(),
                                   zune_core::DecoderOptions{}.jpeg_set_out_colorspace(
                                       zune_core::ColorSpace::rgba()));
    return decoder.decode(nullptr);
}

// Decodes a raster payload. Rust dispatches per format (png/jpeg/gif/webp);
// JPEG is handled by the zune-jpeg port above, the rest by stb_image.
std::optional<tiny_skia::Pixmap> decode_raster(const usvg::ImageKind& image) {
    if (image.kind == usvg::ImageKindKind::SVG) return std::nullopt;
    if (!image.data || image.data->empty()) return std::nullopt;

    if (image.kind == usvg::ImageKindKind::JPEG) {
        auto rgba = decode_jpeg_rgba(*image.data);
        if (!rgba) return std::nullopt;

        int w = 0, h = 0, channels = 0;
        // Ask stb only for the dimensions of the same payload.
        if (!stbi_info_from_memory(image.data->data(), static_cast<int>(image.data->size()), &w,
                                   &h, &channels)) {
            return std::nullopt;
        }
        auto size = tiny_skia_path::IntSize::from_wh(static_cast<uint32_t>(w),
                                                     static_cast<uint32_t>(h));
        if (!size) return std::nullopt;
        auto pixmap = tiny_skia::Pixmap::new_(size->width(), size->height());
        if (!pixmap) return std::nullopt;
        rgba_to_pixmap(rgba->data(), rgba->size(), *pixmap);
        return pixmap;
    }

    int w = 0, h = 0, channels = 0;
    // Force 4 channels (RGBA) so the byte layout matches Rust's decoders, which
    // all normalize to RGBA before `rgba_to_pixmap`.
    stbi_uc* pixels = stbi_load_from_memory(image.data->data(),
                                            static_cast<int>(image.data->size()),
                                            &w, &h, &channels, 4);
    if (!pixels) return std::nullopt;

    auto size = tiny_skia_path::IntSize::from_wh(static_cast<uint32_t>(w),
                                                 static_cast<uint32_t>(h));
    if (!size) {
        stbi_image_free(pixels);
        return std::nullopt;
    }
    auto pixmap = tiny_skia::Pixmap::new_(size->width(), size->height());
    if (!pixmap) {
        stbi_image_free(pixels);
        return std::nullopt;
    }

    rgba_to_pixmap(pixels, static_cast<size_t>(w) * h * 4, *pixmap);
    stbi_image_free(pixels);
    return pixmap;
}

// Port of image.rs render_vector.
std::optional<std::monostate> render_vector(const usvg::Tree& tree,
                                            tiny_skia::Transform transform,
                                            tiny_skia::PixmapMut& pixmap) {
    auto sub_pixmap = tiny_skia::Pixmap::new_(pixmap.width(), pixmap.height());
    if (!sub_pixmap) return std::nullopt; // Rust unwraps.

    tiny_skia::PixmapMut sub_mut = sub_pixmap->as_mut();
    // resvg::render(tree, ...) - the lib.rs overload for a whole tree, not
    // image::render (this module's own entry point).
    resvg::render(tree, transform, sub_mut);

    tiny_skia::PixmapPaint paint;
    pixmap.draw_pixmap(0, 0, sub_pixmap->as_ref(), paint, tiny_skia::Transform::identity(),
                       nullptr);

    return std::monostate{};
}

// Port of image.rs raster_images::render_raster.
std::optional<std::monostate> render_raster(const usvg::ImageKind& image,
                                            tiny_skia::Transform transform,
                                            usvg::ImageRendering rendering_mode,
                                            tiny_skia::PixmapMut& pixmap) {
    auto raster = decode_raster(image);
    if (!raster) return std::nullopt;

    auto size = tiny_skia_path::Size::from_wh(static_cast<float>(raster->width()),
                                              static_cast<float>(raster->height()));
    if (!size) return std::nullopt;
    auto rect = size->to_rect(0.0f, 0.0f);
    if (!rect) return std::nullopt;

    tiny_skia::FilterQuality quality = tiny_skia::FilterQuality::Bicubic;
    switch (rendering_mode) {
        case usvg::ImageRendering::OptimizeQuality: quality = tiny_skia::FilterQuality::Bicubic; break;
        case usvg::ImageRendering::OptimizeSpeed: quality = tiny_skia::FilterQuality::Nearest; break;
        case usvg::ImageRendering::Smooth: quality = tiny_skia::FilterQuality::Bilinear; break;
        case usvg::ImageRendering::HighQuality: quality = tiny_skia::FilterQuality::Bicubic; break;
        case usvg::ImageRendering::CrispEdges: quality = tiny_skia::FilterQuality::Nearest; break;
        case usvg::ImageRendering::Pixelated: quality = tiny_skia::FilterQuality::Nearest; break;
    }

    tiny_skia::Paint paint;
    paint.shader = tiny_skia::Pattern::new_(raster->as_ref(), tiny_skia::SpreadMode::Pad,
                                            quality, 1.0f,
                                            tiny_skia::Transform::identity());

    pixmap.fill_rect(*rect, paint, transform, nullptr);

    return std::monostate{};
}

} // namespace

// Port of image.rs render.
void render(const usvg::Image& image, tiny_skia::Transform transform,
            tiny_skia::PixmapMut& pixmap) {
    if (!image.visible) {
        return;
    }

    render_inner(image.kind, transform, image.rendering_mode, pixmap);
}

// Port of image.rs render_inner.
void render_inner(const usvg::ImageKind& image_kind, tiny_skia::Transform transform,
                  usvg::ImageRendering rendering_mode, tiny_skia::PixmapMut& pixmap) {
    if (image_kind.kind == usvg::ImageKindKind::SVG) {
        if (image_kind.svg) render_vector(*image_kind.svg, transform, pixmap);
        return;
    }
    render_raster(image_kind, transform, rendering_mode, pixmap);
}

} // namespace resvg::image
