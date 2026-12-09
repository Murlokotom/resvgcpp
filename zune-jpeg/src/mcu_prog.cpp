// Port of zune-jpeg-0.5.15/src/mcu_prog.rs (the progressive scan loop).

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

#include "idct/scalar.hpp"
#include "mcu.hpp"
#include "upsampler/scalar.hpp"
#include "worker.hpp"

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

/// Port of `JpegDecoder::reset_prog_params`.
void reset_prog_params(JpegDecoder& d, BitStream& stream) {
    stream.reset();
    for (auto& c : d.components) c.dc_pred = 0;
    d.todo = d.restart_interval != 0 ? d.restart_interval : SIZE_MAX;
}

/// Port of `JpegDecoder::parse_entropy_coded_data`.
std::optional<bool> parse_entropy_coded_data(JpegDecoder& d, BitStream& stream,
                                            std::array<std::vector<int16_t>, 4>& buffer,
                                            DecodeErrors* err) {
    reset_prog_params(d, stream);

    if (size_t(d.num_scans) > size_t(d.input_colorspace.num_components())) {
        set_err(err, DecodeErrors::format("Number of scans " + std::to_string(d.num_scans) +
                                          " cannot be greater than number of components, " +
                                          std::to_string(d.input_colorspace.num_components())));
        return std::nullopt;
    }

    if (d.num_scans == 1) {
        if (d.spec_end != 0 && d.spec_start == 0) {
            set_err(err, DecodeErrors::format("Can't merge DC and AC corrupt jpeg"));
            return std::nullopt;
        }

        const size_t k = d.z_order[0];
        if (k >= d.components.size()) {
            set_err(err, DecodeErrors::format("Cannot find component " + std::to_string(k) +
                                              ", corrupt image"));
            return std::nullopt;
        }

        const Components& component = d.components[k];
        const size_t mcu_width =
            (size_t(d.info.width) * component.horizontal_sample + d.h_max * 8 - 1) / (d.h_max * 8);
        const size_t mcu_height =
            (size_t(d.info.height) * component.vertical_sample + d.v_max * 8 - 1) / (d.v_max * 8);
        const size_t stride8 = d.components[k].width_stride / 8;

        for (size_t i = 0; i < mcu_height; ++i) {
            for (size_t j = 0; j < mcu_width; ++j) {
                if (d.spec_start != 0 && d.succ_high == 0 && stream.eob_run > 0) {
                    // EOB runs are consumed without touching the block.
                    --stream.eob_run;
                } else {
                    const size_t start = 64 * (j + i * stride8);
                    if (k >= buffer.size() || start + 64 > buffer[k].size()) {
                        set_err(err, DecodeErrors::format("Slice to Small"));
                        return std::nullopt;
                    }
                    int16_t (&data)[64] = *reinterpret_cast<int16_t (*)[64]>(buffer[k].data() + start);

                    if (d.spec_start == 0) {
                        const size_t pos = d.components[k].dc_huff_table & (MAX_COMPONENTS - 1);
                        if (pos >= MAX_COMPONENTS || !d.dc_huffman_tables[pos]) {
                            set_err(err, DecodeErrors::huffman_decode(
                                             "Huffman table not initialized"));
                            return std::nullopt;
                        }
                        const HuffmanTable& dc_table = *d.dc_huffman_tables[pos];
                        int32_t* dc_pred = &d.components[k].dc_pred;
                        if (d.succ_high == 0) {
                            const auto r = stream.decode_prog_dc_first(d.stream, dc_table,
                                                                       &data[0], dc_pred, err);
                            if (!r) return std::nullopt;
                        } else {
                            const auto r = stream.decode_prog_dc_refine(d.stream, &data[0], err);
                            if (!r) return std::nullopt;
                        }
                    } else {
                        const size_t pos = d.components[k].ac_huff_table;
                        if (pos >= MAX_COMPONENTS || !d.ac_huffman_tables[pos]) {
                            set_err(err, DecodeErrors::huffman_decode(
                                             "Huffman table not initialized"));
                            return std::nullopt;
                        }
                        const HuffmanTable& ac_table = *d.ac_huffman_tables[pos];
                        if (d.succ_high == 0) {
                            const auto r = stream.decode_mcu_ac_first(d.stream, ac_table, data, err);
                            if (!r) return std::nullopt;
                        } else {
                            const auto r =
                                stream.decode_mcu_ac_refine(d.stream, ac_table, data, err);
                            if (!r) return std::nullopt;
                        }
                    }
                }

                d.todo = d.todo > 0 ? d.todo - 1 : SIZE_MAX;
                const auto r = handle_rst_main(d, stream, err);
                if (!r) return std::nullopt;
            }
        }
        return true;
    }

    if (d.spec_end != 0) {
        set_err(err, DecodeErrors::huffman_decode("Can't merge dc and AC corrupt jpeg"));
        return std::nullopt;
    }

    // Interleaved DC scans: components cannot be interleaved in progressive mode,
    // except for the DC coefficients of the first scan.
    for (size_t i = 0; i < d.mcu_y; ++i) {
        for (size_t j = 0; j < d.mcu_x; ++j) {
            for (size_t s = 0; s < size_t(d.num_scans); ++s) {
                const size_t n = d.z_order[s];
                if (n >= d.components.size()) {
                    set_err(err, DecodeErrors::format("Cannot find component " +
                                                      std::to_string(n) + ", corrupt image"));
                    return std::nullopt;
                }
                Components& component = d.components[n];
                if (component.dc_huff_table >= MAX_COMPONENTS ||
                    !d.dc_huffman_tables[component.dc_huff_table]) {
                    set_err(err, DecodeErrors::huffman_decode("Huffman table not initialized"));
                    return std::nullopt;
                }
                const HuffmanTable& table = *d.dc_huffman_tables[component.dc_huff_table];

                for (size_t v_samp = 0; v_samp < component.vertical_sample; ++v_samp) {
                    for (size_t h_samp = 0; h_samp < component.horizontal_sample; ++h_samp) {
                        const size_t x2 = j * component.horizontal_sample + h_samp;
                        const size_t y2 = i * component.vertical_sample + v_samp;
                        const size_t position = 64 * (x2 + y2 * component.width_stride / 8);

                        if (n >= buffer.size() || position + 1 > buffer[n].size()) {
                            set_err(err, DecodeErrors::format("Invalid image"));
                            return std::nullopt;
                        }
                        int16_t* data = buffer[n].data() + position;

                        if (d.succ_high == 0) {
                            const auto r = stream.decode_prog_dc_first(
                                d.stream, table, &data[0], &component.dc_pred, err);
                            if (!r) return std::nullopt;
                        } else {
                            const auto r = stream.decode_prog_dc_refine(d.stream, &data[0], err);
                            if (!r) return std::nullopt;
                        }
                    }
                }
            }
            d.todo = d.todo > 0 ? d.todo - 1 : SIZE_MAX;
            const auto r = handle_rst_main(d, stream, err);
            if (!r) return std::nullopt;
        }
    }
    return true;
}

/// Port of `JpegDecoder::finish_progressive_decoding`.
std::optional<bool> finish_progressive_decoding(JpegDecoder& d,
                                                std::array<std::vector<int16_t>, 4>& block,
                                                uint8_t* pixels, size_t pixels_len,
                                                DecodeErrors* err) {
    const size_t mcu_height =
        d.is_interleaved ? d.mcu_y : ((size_t(d.info.height) + 7) / 8);

    const size_t is_hv = size_t(d.is_interleaved);
    // Rust allocates `is_hv * components[0].width_stride`, but the upsamplers write
    // through `upsample_dest`, which is `width_stride * sample_ratio * 8` long, and
    // `upsample_hv` needs `input.len() * 2` scratch entries. Allocate at least that
    // much so the scratch pointer is never null when a higher ratio is used.
    size_t scratch_size = 0;
    if (!d.components.empty()) {
        size_t max_need = 0;
        for (const auto& c : d.components) {
            max_need = std::max(max_need, c.width_stride * c.sample_ratio.sample() * 8);
        }
        scratch_size = std::max(is_hv * d.components[0].width_stride, max_need);
    }
    const size_t width = size_t(d.info.width);
    const size_t padded_width = calculate_padded_width(width, d.info.sample_ratio);

    std::vector<int16_t> scratch(scratch_size, 0);
    int32_t tmp[64] = {0};

    const size_t out_components = d.options.jpeg_get_out_colorspace().num_components();
    for (size_t pos = 0; pos < d.components.size(); ++pos) {
        Components& comp = d.components[pos];
        const bool allocate = (std::min(out_components - 1, pos) == pos) ||
                              d.input_colorspace.kind == zune_core::ColorSpace::Kind::YCCK ||
                              d.input_colorspace.kind == zune_core::ColorSpace::Kind::CMYK;
        if (allocate) {
            comp.needed = true;
            comp.raw_coeff.assign(comp.width_stride * comp.vertical_sample * 8, 0);
        } else {
            comp.needed = false;
        }
        comp.idct_pos = 0;
    }

    size_t pixels_written = 0;

    for (size_t i = 0; i < mcu_height; ++i) {
        for (size_t position = 0; position < d.components.size(); ++position) {
            Components& component = d.components[position];
            if (!component.needed) continue;
            if (position >= block.size()) continue;
            const auto& qt_table = component.quantization_table;

            // `step` is the number of coefficients handled per MCU row.
            const size_t step = block[position].size() / (mcu_height == 0 ? 1 : mcu_height);
            const size_t start = i * step;
            if (start + step > block[position].size()) {
                set_err(err, DecodeErrors::format("Invalid slice , would panic, invalid image"));
                return std::nullopt;
            }
            const int16_t* slice = block[position].data() + start;

            int16_t* temp_channel = component.raw_coeff.data();
            const size_t temp_len = component.raw_coeff.size();
            const size_t mcu_x = component.width_stride / 8;

            for (size_t k = 0; k < component.vertical_sample; ++k) {
                for (size_t j = 0; j < mcu_x; ++j) {
                    const size_t width_stride = k * 8 * component.width_stride;
                    const size_t sstart = j * 64 + width_stride;
                    if (sstart + 64 > step) {
                        set_err(err, DecodeErrors::format(
                                         "Invalid slice , would panic, invalid image"));
                        return std::nullopt;
                    }
                    const int16_t* qt_slice = slice + sstart;

                    for (size_t z = 0; z < 64; ++z) {
                        tmp[z] = int32_t(qt_slice[z]) * qt_table[z];
                    }

                    if (component.idct_pos > temp_len) {
                        set_err(err, DecodeErrors::format("Invalid IDCT position"));
                        return std::nullopt;
                    }
                    int16_t* sl = temp_channel + component.idct_pos;
                    component.idct_pos += 8;

                    idct::idct_int(tmp, sl, component.width_stride);
                }
                // After writing 8 strides, skip the remaining 7 of the 8-row block.
                component.idct_pos += 7 * component.width_stride;
            }
            component.idct_pos = 0;
        }

        const auto pp = post_process(d, pixels, pixels_len, i, mcu_height, width, padded_width,
                                     &pixels_written, scratch.data(), scratch.size(), err);
        if (!pp) return std::nullopt;
    }
    return true;
}

} // namespace

std::optional<bool> decode_mcu_ycbcr_progressive(JpegDecoder& d, uint8_t* pixels, size_t pixels_len,
                                                 DecodeErrors* err) {
    const auto setup = setup_component_params(d, err);
    if (!setup) return std::nullopt;

    std::array<std::vector<int16_t>, 4> block;
    size_t seen_scans = 1;

    if (d.input_colorspace.kind == zune_core::ColorSpace::Kind::Luma && d.is_interleaved) {
        reset_params(d);
    }
    if (d.is_interleaved) {
        // Port of `set_upsampling`.
        if (!(d.h_max == d.v_max && d.h_max == 1)) {
            for (auto& comp : d.components) {
                const size_t hs = d.h_max / comp.horizontal_sample;
                const size_t vs = d.v_max / comp.vertical_sample;
                if (hs == 1 && vs == 1) {
                    comp.sample_ratio = SampleRatios::none();
                    comp.up_sampler = nullptr;
                } else if (hs == 2 && vs == 1) {
                    comp.sample_ratio = SampleRatios::h();
                    comp.up_sampler = upsampler::upsample_horizontal;
                } else if (hs == 1 && vs == 2) {
                    comp.sample_ratio = SampleRatios::v();
                    comp.up_sampler = upsampler::upsample_vertical;
                } else if (hs == 2 && vs == 2) {
                    comp.sample_ratio = SampleRatios::hv();
                    comp.up_sampler = upsampler::upsample_hv;
                } else {
                    comp.sample_ratio = SampleRatios::generic(hs, vs);
                    comp.up_sampler = upsampler::upsample_generic;
                }
                comp.setup_upsample_scanline();
            }
        }
    }

    size_t mcu_width;
    size_t mcu_height;
    if (d.is_interleaved) {
        mcu_width = d.mcu_x;
        mcu_height = d.mcu_y;
    } else {
        mcu_width = (size_t(d.info.width) + 7) / 8;
        mcu_height = (size_t(d.info.height) + 7) / 8;
    }

    if (d.is_interleaved && d.input_colorspace.num_components() > 1 &&
        d.options.jpeg_get_out_colorspace().num_components() == 1 &&
        (d.info.sample_ratio.kind == SampleRatios::Kind::V ||
         d.info.sample_ratio.kind == SampleRatios::Kind::HV)) {
        mcu_height *= d.v_max;
        mcu_height /= d.h_max;
        d.coeff = 2;
    }

    mcu_width *= 64;

    for (size_t i = 0; i < size_t(d.input_colorspace.num_components()); ++i) {
        if (i >= d.components.size()) break;
        const auto& comp = d.components[i];
        const size_t len = mcu_width * comp.vertical_sample * comp.horizontal_sample * mcu_height;
        block[i].assign(len, 0);
    }

    BitStream stream = BitStream::new_progressive(d.succ_low, d.spec_start, d.spec_end);

    const auto first = parse_entropy_coded_data(d, stream, block, err);
    if (!first) {
        if (d.options.strict_mode()) return std::nullopt;
        return finish_progressive_decoding(d, block, pixels, pixels_len, err);
    }

    if (!stream.marker) {
        set_err(err, DecodeErrors::format("Marker missing where expected"));
        return std::nullopt;
    }
    Marker marker = *stream.marker;
    stream.marker.reset();

    while (marker.kind != Marker::Kind::EOI) {
        if (marker.kind == Marker::Kind::SOS) {
            const auto sos = parse_sos(d, err);
            if (!sos) return std::nullopt;

            stream.update_progressive_params(d.succ_high, d.succ_low, d.spec_start, d.spec_end);

            const auto res = parse_entropy_coded_data(d, stream, block, err);
            if (!res) {
                if (d.options.strict_mode()) return std::nullopt;
                break;
            }

            const auto next = get_marker(d.stream, stream, err);
            if (!next) {
                if (d.options.strict_mode()) return std::nullopt;
                break;
            }
            marker = *next;
            ++seen_scans;
            if (seen_scans > d.options.jpeg_get_max_scans()) {
                set_err(err, DecodeErrors::format(
                                  "Too many scans, exceeded limit of " +
                                  std::to_string(d.options.jpeg_get_max_scans())));
                return std::nullopt;
            }
            stream.reset();
            continue;
        }
        if (marker.kind == Marker::Kind::RST) {
            const auto r = handle_rst(d, stream, err);
            if (!r) return std::nullopt;
        } else {
            const auto r = parse_marker_inner(d, marker, err);
            if (!r) return std::nullopt;
        }

        const auto next = get_marker(d.stream, stream, err);
        if (!next) {
            if (d.options.strict_mode()) return std::nullopt;
            break;
        }
        marker = *next;
    }

    return finish_progressive_decoding(d, block, pixels, pixels_len, err);
}

} // namespace zune_jpeg
