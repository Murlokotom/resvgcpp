// Port of zune-jpeg-0.5.15/src/upsampler/scalar.rs

#include "upsampler/scalar.hpp"

#include <cstddef>

namespace zune_jpeg::upsampler {

void upsample_horizontal(const int16_t* input, size_t input_len, const int16_t* /*ref*/,
                         size_t /*ref_len*/, const int16_t* /*in_near*/, size_t /*in_near_len*/,
                         int16_t* /*scratch*/, size_t /*scratch_len*/, int16_t* output,
                         size_t output_len) {
    // Rust: `assert_eq!(input.len() * 2, output.len())` and
    // `assert!(output.len() > 4 && input.len() > 2)`.
    if (input_len * 2 != output_len || output_len <= 4 || input_len <= 2) return;

    output[0] = input[0];
    output[1] = static_cast<int16_t>((input[0] * 3 + input[1] + 2) >> 2);

    // The readable form of the loop below is
    //   for i in 1..input.len() - 1 {
    //       let sample = 3 * input[i] + 2;
    //       out[i * 2]     = (sample + input[i - 1]) >> 2;
    //       out[i * 2 + 1] = (sample + input[i + 1]) >> 2;
    //   }
    // Rust actually drives this with `output[2..].chunks_exact_mut(2).zip(input.windows(3))`,
    // so the last window starts at `input.len() - 3`, i.e. `i` runs 1..=input_len - 2.
    // Stopping one short leaves the final two samples unwritten.
    for (size_t i = 1; i + 2 <= input_len; ++i) {
        const int32_t sample = 3 * int32_t(input[i]) + 2;
        output[i * 2] = static_cast<int16_t>((sample + input[i - 1]) >> 2);
        output[i * 2 + 1] = static_cast<int16_t>((sample + input[i + 1]) >> 2);
    }

    const size_t out_len = output_len - 2;
    const size_t in_len = input_len - 2;
    // Rust: `let i_last = &input[input_len..]` where input_len == input.len() - 2,
    // so `i_last` is the last two samples.
    const int16_t* i_last = input + in_len;
    output[out_len] = static_cast<int16_t>((3 * int32_t(i_last[1]) + i_last[0] + 2) >> 2);
    output[out_len + 1] = i_last[1];
}

void upsample_vertical(const int16_t* input, size_t input_len, const int16_t* in_near,
                       size_t in_near_len, const int16_t* in_far, size_t in_far_len,
                       int16_t* /*scratch*/, size_t /*scratch_len*/, int16_t* output,
                       size_t output_len) {
    if (input_len * 2 != output_len || in_near_len != input_len || in_far_len != input_len) return;

    const size_t middle = output_len / 2;
    int16_t* out_top = output;
    int16_t* out_bottom = output + middle;

    // Rust: `input.iter().zip(in_near.iter())` destructured as `(near, far)`, so
    // the 3x "near" term is `input[i]` and the "far" term is `in_near[i]`.
    for (size_t i = 0; i < input_len; ++i) {
        out_top[i] = static_cast<int16_t>((((3 * int32_t(input[i])) + 2) + in_near[i]) >> 2);
    }
    // For the second row the far row is `in_far`.
    for (size_t i = 0; i < input_len; ++i) {
        out_bottom[i] = static_cast<int16_t>((((3 * int32_t(input[i])) + 2) + in_far[i]) >> 2);
    }
}

void upsample_hv(const int16_t* input, size_t input_len, const int16_t* in_near, size_t in_near_len,
                 const int16_t* in_far, size_t in_far_len, int16_t* scratch, size_t scratch_len,
                 int16_t* output, size_t output_len) {
    if (input_len * 4 != output_len) return;
    if (input_len * 2 > scratch_len) return;

    // A dummy one-element scratch is enough for the vertical pass: it never
    // touches it, and the real scratch below is exactly `input_len * 2` long,
    // which is what the vertical pass writes.
    int16_t t[1] = {0};
    upsample_vertical(input, input_len, in_near, in_near_len, in_far, in_far_len, t, 1, scratch,
                      input_len * 2);

    // Horizontal upsampling must be done separately for every line, otherwise
    // the edge colours bleed between them.
    const size_t scratch_half = (input_len * 2) / 2;
    const size_t output_half = output_len / 2;
    upsample_horizontal(scratch, scratch_half, nullptr, 0, nullptr, 0, t, 1, output, output_half);
    upsample_horizontal(scratch + scratch_half, scratch_half, nullptr, 0, nullptr, 0, t, 1,
                        output + output_half, output_half);
}

void upsample_generic(const int16_t* input, size_t input_len, const int16_t* /*in_near*/,
                      size_t /*in_near_len*/, const int16_t* /*in_far*/, size_t /*in_far_len*/,
                      int16_t* /*scratch*/, size_t /*scratch_len*/, int16_t* output,
                      size_t output_len) {
    // Nearest neighbour.
    if (input_len == 0) return;
    const size_t difference = output_len / input_len;
    if (difference == 0) return;
    for (size_t i = 0; i < input_len; ++i) {
        for (size_t k = 0; k < difference; ++k) output[i * difference + k] = input[i];
    }
}

} // namespace zune_jpeg::upsampler
