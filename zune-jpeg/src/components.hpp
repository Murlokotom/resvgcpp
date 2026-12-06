// Port of zune-jpeg-0.5.15/src/components.rs

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "errors.hpp"

namespace zune_jpeg {

/// Port of `MAX_COMPONENTS` (from `decoder.rs`).
constexpr size_t MAX_COMPONENTS = 4;
constexpr size_t MAX_SAMP_FACTOR = 4;

/// Port of `ComponentID`.
enum class ComponentID { Y, Cb, Cr, Q };

/// Port of `SampleRatios`.
///
/// C++ deviation: `Generic(usize, usize)` is modelled as a tag plus two payload
/// fields, matching the port's enum-with-payload convention.
struct SampleRatios {
    enum class Kind { HV, V, H, Generic, None };
    Kind kind = Kind::None;
    size_t a = 0;
    size_t b = 0;

    static SampleRatios hv() { return {Kind::HV, 0, 0}; }
    static SampleRatios v() { return {Kind::V, 0, 0}; }
    static SampleRatios h() { return {Kind::H, 0, 0}; }
    static SampleRatios generic(size_t x, size_t y) { return {Kind::Generic, x, y}; }
    static SampleRatios none() { return {Kind::None, 0, 0}; }

    /// Port of `SampleRatios::sample`.
    size_t sample() const {
        switch (kind) {
            case Kind::HV: return 4;
            case Kind::V:
            case Kind::H: return 2;
            case Kind::Generic: return a * b;
            case Kind::None: return 1;
        }
        return 1;
    }

    bool operator==(const SampleRatios& o) const {
        return kind == o.kind && a == o.a && b == o.b;
    }
};

/// Port of `UpSampler`: a function pointer, as in Rust.
using UpSampler = void (*)(const int16_t* input, size_t input_len, const int16_t* in_near,
                           size_t in_near_len, const int16_t* in_far, size_t in_far_len,
                           int16_t* scratch, size_t scratch_len, int16_t* output,
                           size_t output_len);

/// Port of `Components`: component data from the start of frame.
struct Components {
    ComponentID component_id = ComponentID::Y;
    /// Sub-sampling ratio in the y-plane.
    size_t vertical_sample = 0;
    /// Sub-sampling ratio in the x-plane.
    size_t horizontal_sample = 0;
    size_t dc_huff_table = 0;
    size_t ac_huff_table = 0;
    uint8_t quantization_table_number = 0;
    /// The quantization table this component uses.
    int32_t quantization_table[64] = {};
    /// DC prediction for this component.
    int32_t dc_pred = 0;
    UpSampler up_sampler = nullptr;
    /// How many pixels to the next line.
    size_t width_stride = 0;
    /// Component ID for progressive decoding.
    uint8_t id = 0;
    /// Whether this component has to be decoded.
    bool needed = true;

    std::vector<int16_t> raw_coeff;
    std::vector<int16_t> upsample_dest;
    /// Previous row, used for MCU boundaries.
    std::vector<int16_t> row_up;
    /// Current row, used for MCU boundaries.
    std::vector<int16_t> row;
    std::vector<int16_t> first_row_upsample_dest;

    size_t idct_pos = 0;
    size_t x = 0;
    size_t w2 = 0;
    size_t y = 0;
    SampleRatios sample_ratio = SampleRatios::none();
    /// "a very annoying bug"
    size_t fix_an_annoying_bug = 1;

    /// Port of `Components::from`.
    static std::optional<Components> from(const uint8_t a[3], uint8_t pos,
                                          DecodeErrors* err = nullptr);

    /// Port of `Components::setup_upsample_scanline`.
    void setup_upsample_scanline();
};

} // namespace zune_jpeg
