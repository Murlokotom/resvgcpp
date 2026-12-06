// Port of resvg/crates/resvg/src/mask.rs

#include "resvg/src/mask.hpp"

#include <cstdint>

#include "resvg/src/render.hpp"
#include "tiny-skia/src/mask.hpp"
#include "../../tiny-skia-path/src/path_builder.hpp"

namespace resvg::mask {

namespace {

// Port of mask.rs SRGB_TO_LINEAR_RGB_TABLE.
constexpr uint8_t SRGB_TO_LINEAR_RGB_TABLE[256] = {
    0,   0,   0,   0,   0,   0,  0,    1,   1,   1,   1,   1,   1,   1,   1,   1,
    1,   1,   2,   2,   2,   2,  2,    2,   2,   2,   3,   3,   3,   3,   3,   3,
    4,   4,   4,   4,   4,   5,  5,    5,   5,   6,   6,   6,   6,   7,   7,   7,
    8,   8,   8,   8,   9,   9,  9,   10,  10,  10,  11,  11,  12,  12,  12,  13,
    13,  13,  14,  14,  15,  15,  16,  16,  17,  17,  17,  18,  18,  19,  19,  20,
    20,  21,  22,  22,  23,  23,  24,  24,  25,  25,  26,  27,  27,  28,  29,  29,
    30,  30,  31,  32,  32,  33,  34,  35,  35,  36,  37,  37,  38,  39,  40,  41,
    41,  42,  43,  44,  45,  45,  46,  47,  48,  49,  50,  51,  51,  52,  53,  54,
    55,  56,  57,  58,  59,  60,  61,  62,  63,  64,  65,  66,  67,  68,  69,  70,
    71,  72,  73,  74,  76,  77,  78,  79,  80,  81,  82,  84,  85,  86,  87,  88,
    90,  91,  92,  93,  95,  96,  97,  99, 100, 101, 103, 104, 105, 107, 108, 109,
    111, 112, 114, 115, 116, 118, 119, 121, 122, 124, 125, 127, 128, 130, 131, 133,
    134, 136, 138, 139, 141, 142, 144, 146, 147, 149, 151, 152, 154, 156, 157, 159,
    161, 163, 164, 166, 168, 170, 171, 173, 175, 177, 179, 181, 183, 184, 186, 188,
    190, 192, 194, 196, 198, 200, 202, 204, 206, 208, 210, 212, 214, 216, 218, 220,
    222, 224, 226, 229, 231, 233, 235, 237, 239, 242, 244, 246, 248, 250, 253, 255,
};

// Port of mask.rs into_linear_rgb.
void into_linear_rgb(uint8_t* data, size_t len) {
    for (size_t i = 0; i + 3 < len; i += 4) {
        float a = static_cast<float>(data[i + 3]) / 255.0f;
        auto convert = [a](uint8_t c) -> uint8_t {
            // Rust: SRGB_TO_LINEAR_RGB_TABLE[(c as f32 / a + 0.5) as u8 as usize]
            // `as u8` saturates and maps NaN to 0.
            float idx = static_cast<float>(c) / a + 0.5f;
            uint8_t idx8 = idx >= 255.0f ? 255 : static_cast<uint8_t>(idx);
            uint8_t lin = SRGB_TO_LINEAR_RGB_TABLE[idx8];
            return static_cast<uint8_t>(static_cast<float>(lin) * a + 0.5f);
        };
        data[i] = convert(data[i]);
        data[i + 1] = convert(data[i + 1]);
        data[i + 2] = convert(data[i + 2]);
    }
}

} // namespace

// Port of mask.rs apply.
void apply(const usvg::Mask& mask, const Context& ctx, tiny_skia::Transform transform,
           tiny_skia::Pixmap& pixmap) {
    if (!mask.root || mask.root->children.empty()) {
        pixmap.fill(tiny_skia::Color::TRANSPARENT);
        return;
    }

    auto mask_pixmap = tiny_skia::Pixmap::new_(pixmap.width(), pixmap.height());
    if (!mask_pixmap) return; // Rust unwraps; the size is already valid.

    {
        // TODO (as in Rust): only when needed.
        // Mask has to be clipped by mask.rect.
        auto alpha_mask = tiny_skia::Mask::new_(pixmap.width(), pixmap.height());
        if (!alpha_mask) return; // Rust unwraps; same as above.

        auto rect_path = tiny_skia::PathBuilder::from_rect(mask.rect.to_rect());
        alpha_mask->fill_path(rect_path, tiny_skia::FillRule::Winding, true, transform);

        tiny_skia::PixmapMut mask_mut = mask_pixmap->as_mut();
        render_nodes(*mask.root, ctx, transform, mask_mut);

        mask_pixmap->apply_mask(*alpha_mask);
    }

    if (mask.mask) {
        apply(*mask.mask, ctx, transform, pixmap);
    }

    tiny_skia::MaskType mask_type = mask.kind == usvg::MaskType::Luminance
                                        ? tiny_skia::MaskType::Luminance
                                        : tiny_skia::MaskType::Alpha;

    if (mask.kind == usvg::MaskType::Luminance &&
        mask.color_interpolation == usvg::ColorInterpolation::LinearRGB) {
        into_linear_rgb(mask_pixmap->data_mut(),
                        static_cast<size_t>(mask_pixmap->width()) * mask_pixmap->height() * 4);
    }

    tiny_skia::Mask tiny_mask =
        tiny_skia::Mask::from_pixmap(mask_pixmap->as_ref(), mask_type);
    pixmap.apply_mask(tiny_mask);
}

} // namespace resvg::mask
