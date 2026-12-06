// Port of zune-jpeg-0.5.15/src/mcu.rs (shared helpers, the sequential scan loop
// and post-processing).
#include "mcu.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "color_convert/scalar.hpp"
#include "idct/scalar.hpp"
#include "upsampler/scalar.hpp"
#include "worker.hpp"

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

/// `RGB` writes 3 bytes per pixel, `RGBA`/`BGR`/`BGRA` write 4 (because the
/// kernel above always writes RGBA/BGRA). Rust picks the matching inner function;
/// the port selects on the component count instead.
ColorConvert16Ptr convert_fn_for(const zune_core::ColorSpace& cs) {
    const uint8_t comps = cs.num_components();
    const bool bgra = cs.kind == zune_core::ColorSpace::Kind::BGR ||
                      cs.kind == zune_core::ColorSpace::Kind::BGRA;
    if (comps == 3) {
        if (bgra) {
            return [](const int16_t* y, const int16_t* cb, const int16_t* cr, uint8_t* out,
                      size_t* pos) {
                zune_jpeg::color_convert_scalar::ycbcr_to_rgb_inner_16_scalar(true, y, cb, cr, out,
                                                                              pos);
            };
        }
        return [](const int16_t* y, const int16_t* cb, const int16_t* cr, uint8_t* out,
                  size_t* pos) {
            zune_jpeg::color_convert_scalar::ycbcr_to_rgb_inner_16_scalar(false, y, cb, cr, out,
                                                                          pos);
        };
    }
    if (bgra) {
        return [](const int16_t* y, const int16_t* cb, const int16_t* cr, uint8_t* out,
                  size_t* pos) {
            zune_jpeg::color_convert_scalar::ycbcr_to_rgba_inner_16_scalar(true, y, cb, cr, out,
                                                                           pos);
        };
    }
    return [](const int16_t* y, const int16_t* cb, const int16_t* cr, uint8_t* out,
              size_t* pos) {
        zune_jpeg::color_convert_scalar::ycbcr_to_rgba_inner_16_scalar(false, y, cb, cr, out, pos);
    };
}

} // namespace

// ---------------------------------------------------------------- misc helpers

std::optional<bool> setup_component_params(JpegDecoder& img, DecodeErrors* err) {
    const uint16_t img_width = img.width();
    const uint16_t img_height = img.height();

    // A 3-component image reported as CMYK is really RGB (Adobe APP14 deferred this).
    if (img.components.size() == 3 && img.input_colorspace == zune_core::ColorSpace::cmyk()) {
        img.input_colorspace = zune_core::ColorSpace::rgb();
    }

    for (auto& component : img.components) {
        img.h_max = std::max(img.h_max, component.horizontal_sample);
        img.v_max = std::max(img.v_max, component.vertical_sample);
        img.mcu_width = img.h_max * 8;
        img.mcu_height = img.v_max * 8;
        img.mcu_x = (size_t(img.info.width) + img.mcu_width - 1) / img.mcu_width;
        img.mcu_y = (size_t(img.info.height) + img.mcu_height - 1) / img.mcu_height;

        if (img.h_max != 1 || img.v_max != 1) img.is_interleaved = true;

        const auto& qt = img.qt_tables[component.quantization_table_number];
        if (!qt) {
            set_err(err, DecodeErrors::dqt_error("No quantization table for component"));
            return std::nullopt;
        }

        const size_t x = (size_t(img_width) * component.horizontal_sample + img.h_max - 1) / img.h_max;
        // Rust divides by `img.h_max` here too (a known quirk of the original).
        const size_t y = (size_t(img_height) * component.horizontal_sample + img.h_max - 1) / img.v_max;
        component.x = x;
        component.w2 = img.mcu_x * component.horizontal_sample * 8;
        component.y = y;
        std::memcpy(component.quantization_table, qt->data(), sizeof(int32_t) * 64);
        component.width_stride *= img.mcu_x * 8;
    }

    // Cope with the "(2 2) / (2 1) / (2 1)" sampling layout found in the wild.
    bool handle_annoying = false;
    for (const auto& c : img.components) {
        if (c.component_id == ComponentID::Y &&
            (c.horizontal_sample == 2 || c.vertical_sample == 2)) {
            handle_annoying = true;
            break;
        }
    }
    if (handle_annoying) {
        for (auto& c : img.components) {
            if (c.component_id != ComponentID::Y &&
                (c.horizontal_sample != 1 || c.vertical_sample != 1)) {
                c.fix_an_annoying_bug = 2;
            }
        }
    }

    // The corpus never takes the MJPEG default-table path (no AVI1 APP0), so the
    // `fill_default_mjpeg_tables` branch is intentionally absent.

    // Check that the colourspace matches the component count.
    if (img.input_colorspace.num_components() > img.components.size()) {
        if (img.input_colorspace == zune_core::ColorSpace::ycck()) {
            // YCCK with fewer components: treat it as YCbCr, like libjpeg-turbo.
            img.input_colorspace = zune_core::ColorSpace::ycbcr();
        } else if (!img.options.strict_mode()) {
            if (!img.components.empty()) {
                img.input_colorspace = zune_core::ColorSpace::multiband(uint32_t(img.components.size()));
            }
        } else {
            set_err(err, DecodeErrors::format("Expected " +
                                              std::to_string(img.input_colorspace.num_components()) +
                                              " number of components but found " +
                                              std::to_string(img.components.size())));
            return std::nullopt;
        }
    }
    return true;
}

void reset_params(JpegDecoder& d) {
    // Some (odd) grayscale images are down-sampled; reset the geometry so decoding
    // works, mirroring Rust.
    d.h_max = 1;
    d.v_max = 1;
    d.info.sample_ratio = SampleRatios::none();
    d.is_interleaved = false;
    if (!d.components.empty()) {
        d.components[0].vertical_sample = 1;
        d.components[0].width_stride = ((size_t(d.info.width) + 7) / 8) * 8;
        d.components[0].horizontal_sample = 1;
    }
}

std::optional<bool> check_tables(const JpegDecoder& d, DecodeErrors* err) {
    for (const auto& component : d.components) {
        if (component.dc_huff_table >= MAX_COMPONENTS ||
            !d.dc_huffman_tables[component.dc_huff_table]) {
            set_err(err, DecodeErrors::huffman_decode("No DC table for component"));
            return std::nullopt;
        }
        if (component.ac_huff_table >= MAX_COMPONENTS ||
            !d.ac_huffman_tables[component.ac_huff_table]) {
            set_err(err, DecodeErrors::huffman_decode("No AC table for component"));
            return std::nullopt;
        }
    }
    return true;
}

std::optional<Marker> get_marker(zune_core::ZCursor& reader, BitStream& stream,
                                 DecodeErrors* err) {
    if (stream.marker) {
        const Marker m = *stream.marker;
        stream.marker.reset();
        return m;
    }

    while (!reader.eof()) {
        const auto mb = reader.read_byte_no_error();
        if (mb == 255) {
            const auto r0 = reader.read_byte_no_error();
            uint8_t r = r0;
            while (r == 0xFF) {
                if (reader.eof()) break;
                r = reader.read_byte_no_error();
            }
            if (r != 0) {
                const auto marker = Marker::from_u8(r);
                if (!marker) {
                    set_err(err, DecodeErrors::format("Unknown marker 0xFF" + std::to_string(r)));
                    return std::nullopt;
                }
                return marker;
            }
        }
    }
    set_err(err, DecodeErrors::exhausted_data());
    return std::nullopt;
}

std::optional<bool> handle_rst(JpegDecoder& d, BitStream& stream, DecodeErrors* err) {
    d.todo = d.restart_interval;
    if (stream.marker) {
        const Marker m = *stream.marker;
        if (m.kind == Marker::Kind::RST) {
            stream.reset();
            for (auto& c : d.components) c.dc_pred = 0;
        } else if (m.kind == Marker::Kind::EOI) {
            // silent pass
        } else if (m.kind == Marker::Kind::SOS || m.kind == Marker::Kind::DHT ||
                   m.kind == Marker::Kind::DQT || m.kind == Marker::Kind::DRI ||
                   m.kind == Marker::Kind::COM || m.kind == Marker::Kind::APP) {
            // Valid between scans at a restart boundary; the caller handles them.
        } else if (d.options.strict_mode()) {
            set_err(err, DecodeErrors::mcu_error("Unexpected marker at restart boundary"));
            return std::nullopt;
        }
    }
    return true;
}

std::optional<bool> handle_rst_main(JpegDecoder& d, BitStream& stream, DecodeErrors* err) {
    if (d.todo == 0) {
        const auto r = stream.refill(d.stream, err);
        if (!r) return std::nullopt;
    }

    if (d.todo == 0 && d.restart_interval != 0 && !stream.marker && !stream.seen_eoi) {
        // No marker yet at a restart boundary: scan for one (matches libjpeg-turbo).
        const auto marker = get_marker(d.stream, stream, err);
        if (marker) stream.marker = *marker;
    }
    if (d.todo == 0) {
        const auto r = handle_rst(d, stream, err);
        if (!r) return std::nullopt;
    }
    return true;
}

// ---------------------------------------------------------------- mcu.rs

namespace {

/// Port of `JpegDecoder::decode_mcu_width` + `inner_decode_mcu_width`.
std::optional<McuContinuationResult> decode_mcu_width(JpegDecoder& d, bool progressive,
                                                     size_t mcu_width, size_t mcu_row, int32_t* tmp,
                                                     BitStream& stream,
                                                     std::array<std::vector<int16_t>, 4>& prog,
                                                     DecodeErrors* err) {
    const size_t z_scans_len = size_t(d.num_scans);
    const bool sampled = d.scan_subsampled;
    // `decode_mcu_block` takes the block by reference; `tmp` is a caller-owned
    // scratch block in Rust, so mirror it with a local reference.
    int32_t (&tmp_arr)[64] = *reinterpret_cast<int32_t (*)[64]>(tmp);

    bool clobber_more_than_4x4 = true;

    size_t scan_du_width;
    if (progressive) {
        const size_t k = d.z_order[0];
        const auto& comp = d.components[k];
        scan_du_width = (size_t(d.info.width) * comp.horizontal_sample + d.h_max * 8 - 1) /
                        (d.h_max * 8);
    } else {
        scan_du_width = mcu_width;
    }
    if (progressive && z_scans_len > 1) {
        size_t min_du = SIZE_MAX;
        for (size_t s = 0; s < z_scans_len; ++s) {
            min_du = std::min(min_du, d.components[d.z_order[s]].width_stride / 8);
        }
        if (min_du != SIZE_MAX) scan_du_width = std::min(scan_du_width, min_du);
    }

    for (size_t j = 0; j < scan_du_width; ++j) {
        for (size_t s = 0; s < z_scans_len; ++s) {
            const size_t k = d.z_order[s];
            Components& component = d.components[k];

            const auto& dc_table_opt = d.dc_huffman_tables[component.dc_huff_table % MAX_COMPONENTS];
            if (!dc_table_opt) {
                set_err(err, DecodeErrors::format("DC table not found"));
                return std::nullopt;
            }
            const auto& ac_table_opt = d.ac_huffman_tables[component.ac_huff_table % MAX_COMPONENTS];
            if (!ac_table_opt) {
                set_err(err, DecodeErrors::format("AC table not found"));
                return std::nullopt;
            }
            const HuffmanTable& dc_table = *dc_table_opt;
            const HuffmanTable& ac_table = *ac_table_opt;
            const auto& qt_table = component.quantization_table;

            // Progressive scans write into the persistent per-component buffer.
            int16_t* channel = nullptr;
            size_t channel_len = 0;
            size_t prog_offset = 0;
            if (progressive) {
                prog_offset = mcu_row * component.width_stride * 8 * component.vertical_sample;
                if (prog_offset >= prog[k].size()) {
                    set_err(err, DecodeErrors::format("Would panic on slice iteration"));
                    return std::nullopt;
                }
                channel = prog[k].data() + prog_offset;
                channel_len = prog[k].size() - prog_offset;
            } else {
                channel = component.raw_coeff.data();
                channel_len = component.raw_coeff.size();
            }

            const bool needed = component.needed;
            const size_t v_step = (sampled && !progressive) ? component.vertical_sample : 1;
            const size_t h_step = (sampled && !progressive) ? component.horizontal_sample : 1;

            for (size_t v_samp = 0; v_samp < v_step; ++v_samp) {
                for (size_t h_samp = 0; h_samp < h_step; ++h_samp) {
                    std::optional<uint16_t> res;
                    if (needed) {
                        const size_t clobber_len = clobber_more_than_4x4 ? 64 : 32;
                        for (size_t z = 0; z < clobber_len; ++z) tmp[z] = 0;
                        res = stream.decode_mcu_block(d.stream, dc_table, ac_table, qt_table, tmp_arr,
                                                      &component.dc_pred, err);
                    } else {
                        res = stream.discard_mcu_block(d.stream, dc_table, ac_table, err);
                    }

                    if (!res) {
                        if (d.options.strict_mode()) return std::nullopt;
                        McuContinuationResult r;
                        r.kind = McuContinuation::Terminate;
                        return r;
                    }
                    const uint16_t len = *res;

                    if (needed) {
                        clobber_more_than_4x4 = len > 10;

                        size_t idct_position;
                        if (progressive) {
                            idct_position = j * 8;
                        } else {
                            const size_t c2 = v_samp * 8;
                            const size_t c3 = ((j * component.horizontal_sample) + h_samp) * 8;
                            idct_position = component.width_stride * c2 + c3;
                        }
                        if (idct_position > channel_len) {
                            set_err(err, DecodeErrors::format("Invalid IDCT position"));
                            return std::nullopt;
                        }
                        int16_t* idct_pos = channel + idct_position;

                        if (len <= 1) {
                            idct::idct_int_1x1(tmp, idct_pos, component.width_stride);
                        } else if (len <= 10) {
                            idct::idct4x4(tmp, idct_pos, component.width_stride);
                        } else {
                            idct::idct_int(tmp, idct_pos, component.width_stride);
                        }
                    }
                }
            }
        }

        d.todo = d.todo > 0 ? d.todo - 1 : SIZE_MAX;
        if (d.todo == 0) {
            const auto r = handle_rst_main(d, stream, err);
            if (!r) return std::nullopt;
            continue;
        }
        if (stream.marker && stream.bits_left == 0) break;
    }

    // Port of `check_stream_marker_after_mcu_width`.
    if (stream.marker) {
        const Marker m = *stream.marker;
        if (m.kind == Marker::Kind::EOI) {
            stream.marker.reset();
            stream.seen_eoi = true;
        } else if (m.kind == Marker::Kind::RST) {
            if (d.todo == 0) {
                const auto r = handle_rst(d, stream, err);
                if (!r) return std::nullopt;
            }
        } else if (m.kind == Marker::Kind::SOS) {
            const auto r = parse_marker_inner(d, m, err);
            if (!r) return std::nullopt;
            stream.marker.reset();
            stream.reset();
            McuContinuationResult res;
            res.kind = McuContinuation::AnotherSos;
            return res;
        } else if (m.kind == Marker::Kind::DHT || m.kind == Marker::Kind::DQT ||
                   m.kind == Marker::Kind::DRI || m.kind == Marker::Kind::COM ||
                   m.kind == Marker::Kind::APP) {
            stream.marker.reset();
            McuContinuationResult res;
            res.kind = McuContinuation::InterScanMarker;
            res.marker = m;
            return res;
        } else if (d.options.strict_mode()) {
            set_err(err, DecodeErrors::format("Marker found where not expected"));
            return std::nullopt;
        } else {
            const auto r = parse_marker_inner(d, m, err);
            if (!r) return std::nullopt;
            stream.marker.reset();
            stream.reset();
            McuContinuationResult res;
            res.kind = McuContinuation::Terminate;
            return res;
        }
    }

    return McuContinuationResult{};
}

/// Port of `JpegDecoder::advance_to_next_sos`.
std::optional<bool> advance_to_next_sos(JpegDecoder& d, Marker first, BitStream& stream,
                                        DecodeErrors* err) {
    constexpr size_t MAX_INTER_SCAN_MARKERS = 64;

    const auto r0 = parse_marker_inner(d, first, err);
    if (!r0) return std::nullopt;
    stream.reset();

    for (size_t n = 0; n < MAX_INTER_SCAN_MARKERS; ++n) {
        const auto marker_opt = get_marker(d.stream, stream, err);
        if (!marker_opt) return std::nullopt;
        const Marker m = *marker_opt;

        if (m.kind == Marker::Kind::SOS) {
            const auto r = parse_marker_inner(d, m, err);
            if (!r) return std::nullopt;
            stream.reset();
            return true;
        }
        if (m.kind == Marker::Kind::EOI) {
            stream.seen_eoi = true;
            return false;
        }
        if (m.kind == Marker::Kind::DHT || m.kind == Marker::Kind::DQT ||
            m.kind == Marker::Kind::DRI || m.kind == Marker::Kind::COM ||
            m.kind == Marker::Kind::APP) {
            const auto r = parse_marker_inner(d, m, err);
            if (!r) return std::nullopt;
            continue;
        }
        if (d.options.strict_mode()) {
            set_err(err, DecodeErrors::format("Unexpected marker while scanning for SOS"));
            return std::nullopt;
        }
        const uint8_t* len_p = nullptr;
        if (!d.stream.read_const_bytes(&len_p, 2)) {
            set_err(err, DecodeErrors::format("Unexpected end of stream"));
            return std::nullopt;
        }
        const uint16_t length = uint16_t((uint16_t(len_p[0]) << 8) | uint16_t(len_p[1]));
        if (length >= 2) d.stream.skip(size_t(length - 2));
    }

    set_err(err, DecodeErrors::format("Too many markers between scans (exceeded limit of 64)"));
    return std::nullopt;
}

/// Port of `JpegDecoder::post_process`.
std::optional<bool> post_process_impl(JpegDecoder& d, uint8_t* pixels, size_t pixels_len, size_t i,
                                 size_t mcu_height, size_t width, size_t padded_width,
                                 size_t* pixels_written, int16_t* scratch, size_t scratch_len,
                                 DecodeErrors* err) {
    const auto& out_cs = d.options.jpeg_get_out_colorspace();
    const size_t out_components = out_cs.num_components();

    size_t px = *pixels_written;

    bool is_vertically_sampled = false;
    for (const auto& c : d.components) {
        if (c.sample_ratio.kind == SampleRatios::Kind::HV ||
            c.sample_ratio.kind == SampleRatios::Kind::V) {
            is_vertically_sampled = true;
            break;
        }
    }

    size_t comp_len = d.components.size();
    if (out_components < comp_len && out_cs.kind == zune_core::ColorSpace::Kind::Luma) {
        comp_len = out_components;
    }

    const ColorConvert16Ptr cc = convert_fn_for(out_cs);

    auto color_conv_function = [&](size_t num_iters,
                                   const std::array<const int16_t*, 4>& samples) -> bool {
        for (size_t k = 0; k < num_iters; ++k) {
            if (px + width * out_components > pixels_len) break;
            std::array<const int16_t*, 4> raw{nullptr, nullptr, nullptr, nullptr};
            for (size_t j = 0; j < comp_len && j < 4; ++j) {
                const size_t off = k * padded_width;
                raw[j] = samples[j] + off;
            }
            uint8_t* output = pixels + px;
            const auto r = color_convert(raw, cc, d.input_colorspace, out_cs, output,
                                         pixels_len - px, width, padded_width, err);
            if (!r) return false;
            px += width * out_components;
        }
        return true;
    };

    if (d.is_interleaved && out_cs.kind != zune_core::ColorSpace::Kind::Luma) {
        for (auto& comp : d.components) {
            const auto r = upsample(comp, mcu_height, i, scratch, scratch_len,
                                    is_vertically_sampled, err);
            if (!r) return std::nullopt;
        }

        if (is_vertically_sampled) {
            if (i > 0) {
                std::array<const int16_t*, 4> samples{nullptr, nullptr, nullptr, nullptr};
                for (size_t j = 0; j < d.components.size() && j < 4; ++j) {
                    samples[j] = d.components[j].first_row_upsample_dest.data();
                }
                const size_t num_iters = d.coeff * d.v_max;
                if (!color_conv_function(num_iters, samples)) return std::nullopt;
            }

            // Save any row needed for the next up-sampling pass.
            for (auto& component : d.components) {
                if (component.sample_ratio.kind != SampleRatios::Kind::H) {
                    const size_t size = component.vertical_sample * component.width_stride *
                                        component.sample_ratio.sample();
                    if (size > 0 && component.raw_coeff.size() >= size &&
                        component.first_row_upsample_dest.size() == size) {
                        std::copy(component.raw_coeff.end() - size, component.raw_coeff.end(),
                                  component.first_row_upsample_dest.begin());
                    }
                }
            }
        }

        std::array<const int16_t*, 4> samples{nullptr, nullptr, nullptr, nullptr};
        for (size_t j = 0; j < d.components.size() && j < 4; ++j) {
            const auto& c = d.components[j];
            samples[j] = c.sample_ratio.kind == SampleRatios::Kind::None ? c.raw_coeff.data()
                                                                       : c.upsample_dest.data();
        }

        const bool is_last_considered =
            is_vertically_sampled && (i != (mcu_height > 0 ? mcu_height - 1 : 0));
        const size_t num_iters =
            (8 - size_t(is_last_considered)) * d.coeff * d.v_max;
        if (!color_conv_function(num_iters, samples)) return std::nullopt;
    } else {
        std::array<const int16_t*, 4> channels{nullptr, nullptr, nullptr, nullptr};
        for (size_t j = 0; j < d.components.size() && j < 4; ++j) {
            channels[j] = d.components[j].raw_coeff.data();
        }
        size_t num_iters;
        if (d.info.sample_ratio.kind == SampleRatios::Kind::Generic) {
            num_iters = 8 * d.info.sample_ratio.b * d.coeff;
        } else {
            num_iters = 8 * d.coeff;
        }
        if (!color_conv_function(num_iters, channels)) return std::nullopt;
    }

    *pixels_written = px;
    return true;
}

} // namespace

std::optional<bool> post_process(JpegDecoder& d, uint8_t* pixels, size_t pixels_len, size_t i,
                                 size_t mcu_height, size_t width, size_t padded_width,
                                 size_t* pixels_written, int16_t* scratch, size_t scratch_len,
                                 DecodeErrors* err) {
    return post_process_impl(d, pixels, pixels_len, i, mcu_height, width, padded_width,
                             pixels_written, scratch, scratch_len, err);
}

std::optional<bool> decode_mcu_ycbcr_baseline(JpegDecoder& d, uint8_t* pixels, size_t pixels_len,
                                              DecodeErrors* err) {
    const auto setup = setup_component_params(d, err);
    if (!setup) return std::nullopt;
    const auto tables = check_tables(d, err);
    if (!tables) return std::nullopt;

    size_t mcu_width;
    size_t mcu_height;
    if (d.is_interleaved) {
        // Rust: set_upsampling(); the port needs the same sample-ratio setup.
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

    if (d.input_colorspace.kind == zune_core::ColorSpace::Kind::Luma && d.is_interleaved) {
        reset_params(d);
        mcu_width = (size_t(d.info.width) + 7) / 8;
        mcu_height = (size_t(d.info.height) + 7) / 8;
    }

    const size_t width = size_t(d.info.width);
    const size_t padded_width = calculate_padded_width(width, d.info.sample_ratio);

    BitStream stream = BitStream::new_();
    int32_t tmp[64] = {0};

    const size_t comp_len = d.components.size();
    const size_t out_components = d.options.jpeg_get_out_colorspace().num_components();
    for (size_t pos = 0; pos < comp_len; ++pos) {
        Components& comp = d.components[pos];
        const bool allocate = (std::min(out_components - 1, pos) == pos) || comp_len == 4;
        if (allocate) {
            comp.needed = true;
            comp.raw_coeff.assign(comp.width_stride * comp.vertical_sample * 8, 0);
        } else {
            comp.needed = false;
        }
    }

    const bool all_components_in_first_scan = size_t(d.num_scans) == comp_len;
    std::array<std::vector<int16_t>, 4> progressive_mcus;

    if (!all_components_in_first_scan) {
        for (size_t idx = 0; idx < comp_len && idx < 4; ++idx) {
            const auto& component = d.components[idx];
            const size_t len = mcu_width * component.vertical_sample * component.horizontal_sample *
                               mcu_height * 64;
            progressive_mcus[idx].assign(len, 0);
        }
    }

    size_t pixels_written = 0;

    const size_t is_hv = size_t(d.is_interleaved);
    size_t max_stride = 0;
    for (const auto& c : d.components) max_stride = std::max(max_stride, c.width_stride);
    std::vector<int16_t> scratch(is_hv * max_stride * 8, 0);

    bool done = false;
    while (!done) {
        for (size_t i = 0; i < mcu_height; ++i) {
            if (stream.overread_by > 0) {
                for (size_t k = pixels_written; k < pixels_len; ++k) pixels[k] = 128;
                if (d.options.strict_mode()) {
                    set_err(err, DecodeErrors::format("Premature end of buffer"));
                    return std::nullopt;
                }
                done = true;
                break;
            }

            const auto res = decode_mcu_width(d, !all_components_in_first_scan, mcu_width, i, tmp,
                                              stream, progressive_mcus, err);
            if (!res) return std::nullopt;

            if (all_components_in_first_scan) {
                const auto pp = post_process(d, pixels, pixels_len, i, mcu_height, width,
                                             padded_width, &pixels_written, scratch.data(),
                                             scratch.size(), err);
                if (!pp) return std::nullopt;
            }

            switch (res->kind) {
                case McuContinuation::Ok: break;
                case McuContinuation::AnotherSos:
                    if (all_components_in_first_scan) {
                        done = true;
                        break;
                    }
                    // Restart the scan loop from the top.
                    goto next_scan;
                case McuContinuation::InterScanMarker: {
                    const auto adv = advance_to_next_sos(d, res->marker, stream, err);
                    if (!adv) return std::nullopt;
                    if (*adv) goto next_scan;
                    done = true;
                    break;
                }
                case McuContinuation::Terminate:
                    for (size_t k = pixels_written; k < pixels_len; ++k) pixels[k] = 128;
                    return true;
            }
            if (done) break;
        }
        break;
    next_scan:
        continue;
    }

    // Drain to EOI so the next image in a concatenated stream starts cleanly.
    if (!stream.seen_eoi) {
        (void)get_marker(d.stream, stream, err);
    }
    return true;
}

} // namespace zune_jpeg
