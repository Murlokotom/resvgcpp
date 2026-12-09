// Port of zune-jpeg-0.5.15/src/worker.rs

#include "worker.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "color_convert/scalar.hpp"

// The scalar colour kernels live in `color_convert_scalar`: Rust's `worker::color_convert`
// function and its `color_convert` module would collide in C++.
namespace cc = ::zune_jpeg::color_convert_scalar;

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

/// Port of `blinn_8x8`: fast `0..255 * 0..255 => 0..255` rounded multiply.
inline uint8_t blinn_8x8(uint8_t in_val, uint8_t y) {
    const int32_t t = int32_t(in_val) * int32_t(y) + 128;
    return static_cast<uint8_t>((t + (t >> 8)) >> 8);
}

/// Rust `x as u8` for `i16` (`as` truncates, it does not saturate).
inline uint8_t to_u8(int16_t v) { return static_cast<uint8_t>(static_cast<uint16_t>(v) & 0xFF); }

/// Port of `convert_luma_to_rgb`.
void convert_luma_to_rgb(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                         size_t width, size_t padded_width, uint8_t* output, size_t out_len) {
    const size_t rows = std::min(out_len / (width * 3), size_t(SIZE_MAX));
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * 3;
        const int16_t* y_w = mcu[0] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            const uint8_t c = to_u8(y_w[x]);
            pix_w[x * 3 + 0] = c;
            pix_w[x * 3 + 1] = c;
            pix_w[x * 3 + 2] = c;
        }
    }
}

/// Port of `convert_luma_to_rgba`.
void convert_luma_to_rgba(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                          size_t width, size_t padded_width, uint8_t* output, size_t out_len) {
    const size_t rows = out_len / (width * 4);
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * 4;
        const int16_t* y_w = mcu[0] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            const uint8_t c = to_u8(y_w[x]);
            pix_w[x * 4 + 0] = c;
            pix_w[x * 4 + 1] = c;
            pix_w[x * 4 + 2] = c;
            pix_w[x * 4 + 3] = 255;
        }
    }
}

/// Port of `copy_removing_padding` (RGB in channel order C, Y, M).
void copy_removing_padding(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                           size_t width, size_t padded_width, uint8_t* output, size_t out_len) {
    const size_t rows = out_len / (width * 3);
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * 3;
        const int16_t* c_w = mcu[0] + r * padded_width;
        const int16_t* m_w = mcu[1] + r * padded_width;
        const int16_t* y_w = mcu[2] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            pix_w[x * 3 + 0] = to_u8(c_w[x]);
            pix_w[x * 3 + 1] = to_u8(y_w[x]);
            pix_w[x * 3 + 2] = to_u8(m_w[x]);
        }
    }
}

/// Port of `copy_removing_padding_4x`.
void copy_removing_padding_4x(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                              size_t width, size_t padded_width, uint8_t* output, size_t out_len) {
    const size_t rows = out_len / (width * 4);
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * 4;
        const int16_t* c_w = mcu[0] + r * padded_width;
        const int16_t* y_w = mcu[1] + r * padded_width;
        const int16_t* m_w = mcu[2] + r * padded_width;
        const int16_t* k_w = mcu[3] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            pix_w[x * 4 + 0] = to_u8(c_w[x]);
            pix_w[x * 4 + 1] = to_u8(y_w[x]);
            pix_w[x * 4 + 2] = to_u8(m_w[x]);
            pix_w[x * 4 + 3] = to_u8(k_w[x]);
        }
    }
}

/// Port of `copy_removing_padding_generic` (only the 2-channel case is reachable).
void copy_removing_padding_generic(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                                   size_t width, size_t padded_width, uint8_t* output,
                                   size_t out_len, size_t channels) {
    if (channels != 2) return;
    const size_t rows = out_len / (width * channels);
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * channels;
        const int16_t* c_w = mcu[0] + r * padded_width;
        const int16_t* k_w = mcu[1] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            pix_w[x * 2 + 0] = to_u8(c_w[x]);
            pix_w[x * 2 + 1] = to_u8(k_w[x]);
        }
    }
}

void color_convert_ycbcr(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu, size_t width,
                         size_t padded_width, const zune_core::ColorSpace& output_colorspace,
                         ColorConvert16Ptr color_convert_16, uint8_t* output, size_t out_len);

/// Port of `color_convert_ycck_to_rgb<NUM_COMPONENTS>`.
void color_convert_ycck_to_rgb(size_t num_components,
                               const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                               size_t width, size_t padded_width,
                               const zune_core::ColorSpace& output_colorspace,
                               ColorConvert16Ptr color_convert_16, uint8_t* output,
                               size_t out_len) {
    color_convert_ycbcr(mcu, width, padded_width, output_colorspace, color_convert_16, output,
                        out_len);
    const size_t rows = out_len / (width * 3);
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * 3;
        const int16_t* m_w = mcu[3] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            const uint8_t m = to_u8(m_w[x]);
            uint8_t* pix = pix_w + x * num_components;
            pix[0] = blinn_8x8(static_cast<uint8_t>(255 - pix[0]), m);
            pix[1] = blinn_8x8(static_cast<uint8_t>(255 - pix[1]), m);
            pix[2] = blinn_8x8(static_cast<uint8_t>(255 - pix[2]), m);
        }
    }
}

/// Port of `color_convert_cymk_to_rgb<NUM_COMPONENTS>`.
void color_convert_cymk_to_rgb(size_t num_components,
                               const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu,
                               size_t width, size_t padded_width, uint8_t* output, size_t out_len) {
    const size_t rows = out_len / (width * num_components);
    for (size_t r = 0; r < rows; ++r) {
        uint8_t* pix_w = output + r * width * num_components;
        const int16_t* c_w = mcu[0] + r * padded_width;
        const int16_t* m_w = mcu[1] + r * padded_width;
        const int16_t* y_w = mcu[2] + r * padded_width;
        const int16_t* k_w = mcu[3] + r * padded_width;
        for (size_t x = 0; x < width; ++x) {
            const uint8_t c = to_u8(c_w[x]);
            const uint8_t m = to_u8(m_w[x]);
            const uint8_t y = to_u8(y_w[x]);
            const uint8_t k = to_u8(k_w[x]);
            uint8_t* pix = pix_w + x * 3;
            pix[0] = blinn_8x8(c, k);
            pix[1] = blinn_8x8(m, k);
            pix[2] = blinn_8x8(y, k);
        }
    }
}

/// Port of `color_convert_ycbcr`. `out_len` is the size of `output`; Rust passes
/// a slice and derives the length from it, this port passes the pointer plus the
/// length, and converts exactly one row, so the length is not read.
void color_convert_ycbcr(const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& mcu, size_t width,
                         size_t padded_width, const zune_core::ColorSpace& output_colorspace,
                         ColorConvert16Ptr color_convert_16, uint8_t* output, size_t out_len) {
    (void)out_len;
    const size_t num_components = output_colorspace.num_components();
    const size_t stride = width * num_components;
    uint8_t temp[64] = {0};

    // `worker.rs::color_convert` converts exactly ONE row per call: the caller
    // (`post_process`/`color_convert_ycbcr`'s Rust counterpart) already advanced
    // the sample pointers to the row it wants, and passes a single-row output
    // slice. Looping over `out_len / stride` here converted far more rows than the
    // caller intends and read past the sample buffers.
    {
        const int16_t* y_width = mcu[0];
        const int16_t* cb_width = mcu[1];
        const int16_t* cr_width = mcu[2];
        uint8_t* out = output;

        if (width < 16) {
            int16_t y_out[16] = {0};
            int16_t cb_out[16] = {0};
            int16_t cr_out[16] = {0};
            // `min(.., 16)` guards the pathological short rows (issue #331).
            const size_t n = std::min(padded_width, size_t(16));
            for (size_t k = 0; k < n; ++k) {
                y_out[k] = y_width[k];
                cb_out[k] = cb_width[k];
                cr_out[k] = cr_width[k];
            }
            size_t pos = 0;
            color_convert_16(y_out, cb_out, cr_out, temp, &pos);
            for (size_t k = 0; k < width * num_components; ++k) out[k] = temp[k];
            return;
        }

        // Chunks of 16 pixels.
        for (size_t x = 0; x + 16 <= width; x += 16) {
            // `output` may be shorter than a full stride on the tail row; the
            // caller passes the remaining length in `output_len`.
            size_t pos = 0;
            color_convert_16(y_width + x, cb_width + x, cr_width + x,
                             out + x * num_components, &pos);
        }
        // Trailing pixels: step back to the last 16-wide window, convert, overwrite.
        {
            const size_t back = width - 16;
            size_t pos = 0;
            color_convert_16(y_width + back, cb_width + back, cr_width + back, temp, &pos);
            const size_t rem_len = stride - back * num_components;
            for (size_t k = 0; k < rem_len && k < 64; ++k) out[back * num_components + k] = temp[k];
        }
    }
}

} // namespace

std::optional<bool> color_convert(
    const std::array<const int16_t*, WORKER_MAX_COMPONENTS>& unprocessed,
    ColorConvert16Ptr color_convert_16, const zune_core::ColorSpace& input_colorspace,
    const zune_core::ColorSpace& output_colorspace, uint8_t* output, size_t output_len, size_t width,
    size_t padded_width, DecodeErrors* err) {
    using K = zune_core::ColorSpace::Kind;

    // Like-to-like conversions just drop the padding.
    if (input_colorspace.num_components() == 3 && input_colorspace == output_colorspace) {
        copy_removing_padding(unprocessed, width, padded_width, output, output_len);
        return true;
    }
    if (input_colorspace.num_components() == 4 && input_colorspace == output_colorspace) {
        copy_removing_padding_4x(unprocessed, width, padded_width, output, output_len);
        return true;
    }

    switch (input_colorspace.kind) {
        case K::YCbCr:
        case K::Luma:
            if (output_colorspace.kind == K::Luma) {
                cc::ycbcr_to_grayscale(unprocessed[0], padded_width, width,
                                                 padded_width, output, output_len);
                return true;
            }
            if (input_colorspace.kind == K::YCbCr &&
                (output_colorspace.kind == K::RGB || output_colorspace.kind == K::RGBA ||
                 output_colorspace.kind == K::BGR || output_colorspace.kind == K::BGRA)) {
                color_convert_ycbcr(unprocessed, width, padded_width, output_colorspace,
                                    color_convert_16, output, output_len);
                return true;
            }
            if (input_colorspace.kind == K::Luma && output_colorspace.kind == K::RGB) {
                convert_luma_to_rgb(unprocessed, width, padded_width, output, output_len);
                return true;
            }
            if (input_colorspace.kind == K::Luma && output_colorspace.kind == K::RGBA) {
                convert_luma_to_rgba(unprocessed, width, padded_width, output, output_len);
                return true;
            }
            break;

        case K::YCCK:
            if (output_colorspace.kind == K::RGB) {
                color_convert_ycck_to_rgb(3, unprocessed, width, padded_width, output_colorspace,
                                          color_convert_16, output, output_len);
                return true;
            }
            if (output_colorspace.kind == K::RGBA) {
                color_convert_ycck_to_rgb(4, unprocessed, width, padded_width, output_colorspace,
                                          color_convert_16, output, output_len);
                return true;
            }
            break;

        case K::CMYK:
            if (output_colorspace.kind == K::RGB) {
                color_convert_cymk_to_rgb(3, unprocessed, width, padded_width, output, output_len);
                return true;
            }
            if (output_colorspace.kind == K::RGBA) {
                color_convert_cymk_to_rgb(4, unprocessed, width, padded_width, output, output_len);
                return true;
            }
            break;

        case K::MultiBand:
            if (input_colorspace.value != 2) {
                set_err(err, DecodeErrors::format("Unknown multiband sample (" +
                                                  std::to_string(input_colorspace.value) +
                                                  "), please share sample"));
                return std::nullopt;
            }
            copy_removing_padding_generic(unprocessed, width, padded_width, output, output_len, 2);
            return true;

        default: break;
    }

    set_err(err, DecodeErrors::format("Unimplemented colorspace mapping"));
    return std::nullopt;
}

std::optional<bool> upsample(Components& component, size_t mcu_height, size_t i,
                             int16_t* upsampler_scratch_space, size_t scratch_len,
                             bool has_vertical_sample, DecodeErrors* err) {
    const size_t stride_bytes_written = component.width_stride * component.sample_ratio.sample();
    const auto& ratio = component.sample_ratio;

    auto call = [&](const int16_t* input, size_t input_len, const int16_t* near, size_t near_len,
                    const int16_t* far, size_t far_len, int16_t* dest, size_t dest_len) {
        component.up_sampler(input, input_len, near, near_len, far, far_len,
                             upsampler_scratch_space, scratch_len, dest, dest_len);
    };

    if (ratio.kind == SampleRatios::Kind::V || ratio.kind == SampleRatios::Kind::HV) {
        // Vertically sampled images cannot upsample the last MCU row of a pass,
        // because the "row down" is not decoded yet. The previous and current rows
        // are carried in `row_up`/`row` and the deferred row is emitted from
        // `first_row_upsample_dest` on the next pass.
        const size_t stride = component.width_stride;

        if (i > 0) {
            // Handle the last MCU of the previous row, which was deferred.
            const int16_t* row = component.row.data();
            const int16_t* row_up = component.row_up.data();
            const int16_t* row_down = component.raw_coeff.data();
            call(row, stride, row_up, stride, row_down, stride,
                 component.first_row_upsample_dest.data(), stride_bytes_written);
        }

        const size_t vstride = component.width_stride * component.vertical_sample;
        const size_t stop_offset = component.raw_coeff.size() / component.width_stride;
        if (component.raw_coeff.size() != stop_offset * vstride) {
            set_err(err, DecodeErrors::format("Invalid component dimensions, would panic"));
            return std::nullopt;
        }

        size_t dest_start = 0;
        for (size_t pos = 0; pos < stop_offset; ++pos) {
            const int16_t* curr_row = component.raw_coeff.data() + pos * component.width_stride;
            const int16_t* row_up = nullptr;
            const int16_t* row_down = nullptr;
            size_t row_up_len = 0;
            size_t row_down_len = 0;
            bool do_upsample = true;

            const int16_t* base = component.raw_coeff.data();

            if (i == 0 && pos == 0) {
                row_up = base + pos * vstride;
                row_up_len = vstride;
                row_down = base + (pos + 1) * vstride;
                row_down_len = vstride;
            } else if (i > 0 && pos == 0) {
                row_up = component.row.data();
                row_up_len = component.row.size();
                row_down = base + (pos + 1) * vstride;
                row_down_len = vstride;
            } else if (i == mcu_height - (mcu_height > 0 ? 1 : 0) && stop_offset > 0 &&
                       pos == stop_offset - 1) {
                row_up = base + (pos - 1) * vstride;
                row_up_len = vstride;
                row_down = base + pos * vstride;
                row_down_len = vstride;
            } else if (pos > 0 && pos + 1 < stop_offset) {
                row_up = base + (pos - 1) * vstride;
                row_up_len = vstride;
                row_down = base + (pos + 1) * vstride;
                row_down_len = vstride;
            } else if (stop_offset > 0 && pos == stop_offset - 1) {
                // Last MCU in the row: stash the rows and defer.
                const int16_t* prev_row = base + (pos - 1) * vstride;
                std::copy(prev_row, prev_row + vstride, component.row_up.begin());
                std::copy(curr_row, curr_row + component.width_stride, component.row.begin());
                do_upsample = false;
            } else {
                set_err(err, DecodeErrors::format("Unexpected upsample position"));
                return std::nullopt;
            }

            if (do_upsample) {
                call(curr_row, component.width_stride, row_up, row_up_len, row_down, row_down_len,
                     component.upsample_dest.data() + dest_start, stride_bytes_written);
                dest_start += stride_bytes_written;
            }
        }
        return true;
    }

    if (ratio.kind == SampleRatios::Kind::H) {
        // Rust resized instead of asserting; keep the same behaviour.
        component.upsample_dest.resize(component.raw_coeff.size() * 2, 0);

        if (has_vertical_sample) {
            // Carry the last MCU row of the previous MCU.
            const size_t length = component.first_row_upsample_dest.size();
            if (length > 0 && component.upsample_dest.size() >= length) {
                std::copy(component.upsample_dest.end() - length, component.upsample_dest.end(),
                          component.first_row_upsample_dest.begin());
            }
        }

        const size_t rows = component.raw_coeff.size() / component.width_stride;
        for (size_t r = 0; r < rows; ++r) {
            call(component.raw_coeff.data() + r * component.width_stride, component.width_stride,
                 nullptr, 0, nullptr, 0,
                 component.upsample_dest.data() + r * component.width_stride * 2,
                 component.width_stride * 2);
        }
        return true;
    }

    if (ratio.kind == SampleRatios::Kind::Generic) {
        const size_t h = ratio.a;
        const size_t v = ratio.b;
        const size_t rows = component.raw_coeff.size() / component.width_stride;
        for (size_t r = 0; r < rows; ++r) {
            int16_t* out = component.upsample_dest.data() + r * component.width_stride * h * v;
            for (size_t row_idx = 0; row_idx < v; ++row_idx) {
                call(component.raw_coeff.data() + r * component.width_stride,
                     component.width_stride, nullptr, 0, nullptr, 0,
                     out + row_idx * component.width_stride * h, component.width_stride * h);
            }
        }
        return true;
    }

    // `SampleRatios::None`: nothing to do.
    return true;
}

} // namespace zune_jpeg
