// Port of zune-jpeg-0.5.15/src/components.rs

#include "components.hpp"

#include <string>

#include "upsampler/scalar.hpp"

namespace zune_jpeg {

namespace {

/// Port of `upsample_no_op` (from `upsampler.rs`): leaves the data untouched.
void upsample_no_op(const int16_t* /*input*/, size_t /*input_len*/, const int16_t* /*in_near*/,
                    size_t /*in_near_len*/, const int16_t* /*in_far*/, size_t /*in_far_len*/,
                    int16_t* /*scratch*/, size_t /*scratch_len*/, int16_t* /*output*/,
                    size_t /*output_len*/) {}

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

bool is_power_of_two(size_t v) { return v != 0 && (v & (v - 1)) == 0; }

} // namespace

std::optional<Components> Components::from(const uint8_t a[3], uint8_t pos, DecodeErrors* err) {
    // The id is a unique identifier; it does not have to be ascending (see
    // tests/inputs/huge_sof_number), so the component's *position* determines
    // its identity.
    ComponentID id;
    switch (pos) {
        case 0: id = ComponentID::Y; break;
        case 1: id = ComponentID::Cb; break;
        case 2: id = ComponentID::Cr; break;
        case 3: id = ComponentID::Q; break;
        default:
            set_err(err, DecodeErrors::format("Unknown component id found," +
                                              std::to_string(pos) +
                                              ", expected value between 1 and 4"));
            return std::nullopt;
    }

    const size_t horizontal_sample = size_t(a[1] >> 4);
    const size_t vertical_sample = size_t(a[1] & 0x0f);
    // Match libjpeg-turbo: reject sampling factors above 4.
    if (horizontal_sample > MAX_SAMP_FACTOR) {
        set_err(err, DecodeErrors::format("Bogus Horizontal Sampling Factor " +
                                          std::to_string(horizontal_sample)));
        return std::nullopt;
    }
    if (vertical_sample > MAX_SAMP_FACTOR) {
        set_err(err, DecodeErrors::format("Bogus Vertical Sampling Factor " +
                                          std::to_string(vertical_sample)));
        return std::nullopt;
    }

    const uint8_t quantization_table_number = a[2];
    if (size_t(quantization_table_number) >= MAX_COMPONENTS) {
        set_err(err, DecodeErrors::format("Too large quantization number :" +
                                          std::to_string(quantization_table_number) +
                                          ", expected value between 0 and " +
                                          std::to_string(MAX_COMPONENTS)));
        return std::nullopt;
    }
    // Upsampling ratios must be powers of two; otherwise the image is corrupt.
    if (!is_power_of_two(horizontal_sample)) {
        set_err(err, DecodeErrors::format("Horizontal sample is not a power of two(" +
                                          std::to_string(horizontal_sample) +
                                          ") cannot decode"));
        return std::nullopt;
    }
    if (vertical_sample == 0) {
        set_err(err, DecodeErrors::format("Vertical sample is zero"));
        return std::nullopt;
    }

    Components c;
    c.component_id = id;
    c.vertical_sample = vertical_sample;
    c.horizontal_sample = horizontal_sample;
    c.quantization_table_number = quantization_table_number;
    // `dc_huff_table`, `ac_huff_table`, `quantization_table` and `dc_pred` are
    // set by the SOF marker.
    c.dc_huff_table = 0;
    c.ac_huff_table = 0;
    c.dc_pred = 0;
    c.up_sampler = upsample_no_op;
    c.width_stride = horizontal_sample;
    c.id = a[0];
    c.needed = true;
    c.idct_pos = 0;
    c.x = 0;
    c.y = 0;
    c.w2 = 0;
    c.sample_ratio = SampleRatios::none();
    c.fix_an_annoying_bug = 1;
    return c;
}

void Components::setup_upsample_scanline() {
    row.assign(width_stride * vertical_sample, 0);
    row_up.assign(width_stride * vertical_sample, 0);
    first_row_upsample_dest.assign(vertical_sample * width_stride * sample_ratio.sample(), 128);
    upsample_dest.assign(width_stride * sample_ratio.sample() * fix_an_annoying_bug * 8, 0);
}

} // namespace zune_jpeg
