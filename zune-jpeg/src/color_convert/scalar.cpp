// Port of zune-jpeg-0.5.15/src/color_convert/scalar.rs

#include "color_convert/scalar.hpp"

#include <algorithm>
#include <cstddef>

namespace zune_jpeg::color_convert_scalar {

namespace {

// Bt.601 full-range inverse coefficients, 14 bits of precision, kept in `i16`
// exactly like the Rust source.
constexpr int16_t Y_CF = 16384;
constexpr int16_t CR_CF = 22970;
constexpr int16_t CB_CF = 29032;
constexpr int16_t C_G_CR_COEF_1 = -11700;
constexpr int16_t C_G_CB_COEF_2 = -5638;
constexpr int16_t YUV_PREC = 14;
// Rounding constant for YUV -> RGB: the floating equivalent of 0.499(9).
constexpr int16_t YUV_RND = (1 << (YUV_PREC - 1)) - 1;

inline uint8_t clamp_i32(int32_t a) {
    return static_cast<uint8_t>(std::clamp(a, 0, 255));
}

} // namespace

void ycbcr_to_rgba_inner_16_scalar(bool bgra, const int16_t y[16], const int16_t cb[16],
                                   const int16_t cr[16], uint8_t* output, size_t* pos) {
    uint8_t* opt = output + *pos;
    for (size_t i = 0; i < 16; ++i) {
        const int32_t crv = int32_t(cr[i]) - 128;
        const int32_t cbv = int32_t(cb[i]) - 128;

        const int32_t y0 = int32_t(y[i]) * int32_t(Y_CF) + int32_t(YUV_RND);

        const int32_t r = (y0 + crv * int32_t(CR_CF)) >> YUV_PREC;
        const int32_t g =
            (y0 + crv * int32_t(C_G_CR_COEF_1) + cbv * int32_t(C_G_CB_COEF_2)) >> YUV_PREC;
        const int32_t b = (y0 + cbv * int32_t(CB_CF)) >> YUV_PREC;

        uint8_t* out = opt + i * 4;
        if (bgra) {
            out[0] = clamp_i32(b);
            out[1] = clamp_i32(g);
            out[2] = clamp_i32(r);
        } else {
            out[0] = clamp_i32(r);
            out[1] = clamp_i32(g);
            out[2] = clamp_i32(b);
        }
        out[3] = 255;
    }
    *pos += 64;
}

void ycbcr_to_rgb_inner_16_scalar(bool bgra, const int16_t y[16], const int16_t cb[16],
                                  const int16_t cr[16], uint8_t* output, size_t* pos) {
    uint8_t* opt = output + *pos;
    for (size_t i = 0; i < 16; ++i) {
        const int32_t crv = int32_t(cr[i]) - 128;
        const int32_t cbv = int32_t(cb[i]) - 128;

        const int32_t y0 = int32_t(y[i]) * int32_t(Y_CF) + int32_t(YUV_RND);

        const int32_t r = (y0 + crv * int32_t(CR_CF)) >> YUV_PREC;
        const int32_t g =
            (y0 + crv * int32_t(C_G_CR_COEF_1) + cbv * int32_t(C_G_CB_COEF_2)) >> YUV_PREC;
        const int32_t b = (y0 + cbv * int32_t(CB_CF)) >> YUV_PREC;

        uint8_t* out = opt + i * 3;
        if (bgra) {
            out[0] = clamp_i32(b);
            out[1] = clamp_i32(g);
            out[2] = clamp_i32(r);
        } else {
            out[0] = clamp_i32(r);
            out[1] = clamp_i32(g);
            out[2] = clamp_i32(b);
        }
    }
    *pos += 48;
}

void ycbcr_to_grayscale(const int16_t* y, size_t y_len, size_t width, size_t padded_width,
                        uint8_t* output, size_t output_len) {
    if (padded_width == 0) return;
    const size_t rows = std::min(y_len / padded_width, output_len / (width == 0 ? 1 : width));
    for (size_t r = 0; r < rows; ++r) {
        const int16_t* y_in = y + r * padded_width;
        uint8_t* out = output + r * width;
        for (size_t k = 0; k < width; ++k) out[k] = static_cast<uint8_t>(y_in[k]);
    }
}

} // namespace zune_jpeg::color_convert_scalar
