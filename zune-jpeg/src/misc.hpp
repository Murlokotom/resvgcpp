// Port of zune-jpeg-0.5.15/src/misc.rs (the parts the decoder needs).

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "components.hpp"

namespace zune_jpeg {

// Start-of-frame marker codes (with the 0xFF prefix already folded in).
constexpr uint16_t START_OF_FRAME_BASE = 0xffc0;
constexpr uint16_t START_OF_FRAME_EXT_SEQ = 0xffc1;
constexpr uint16_t START_OF_FRAME_PROG_DCT = 0xffc2;
constexpr uint16_t START_OF_FRAME_LOS_SEQ = 0xffc3;
constexpr uint16_t START_OF_FRAME_EXT_AR = 0xffc9;
constexpr uint16_t START_OF_FRAME_PROG_DCT_AR = 0xffca;
constexpr uint16_t START_OF_FRAME_LOS_SEQ_AR = 0xffcb;

/// Port of `UN_ZIGZAG`.
///
/// Index from position-in-bitstream to position-in-row-major-order. The extra 16
/// entries keep the hot loop from overflowing the array.
inline constexpr std::array<size_t, 64 + 16> UN_ZIGZAG = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
    // Prevent overflowing.
    63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63,
};

/// Port of `SOFMarkers`: identifies the encoding scheme and whether it is
/// lossy (DCT) or lossless, Huffman or arithmetic.
enum class SOFMarkers {
    BaselineDct,
    ExtendedSequentialHuffman,
    ProgressiveDctHuffman,
    LosslessHuffman,
    ExtendedSequentialDctArithmetic,
    ProgressiveDctArithmetic,
    LosslessArithmetic,
};

/// Port of `SOFMarkers::is_sequential_dct`.
inline bool sof_is_sequential_dct(SOFMarkers m) {
    return m == SOFMarkers::BaselineDct || m == SOFMarkers::ExtendedSequentialHuffman ||
           m == SOFMarkers::ExtendedSequentialDctArithmetic;
}

/// Port of `SOFMarkers::is_lossless`.
inline bool sof_is_lossless(SOFMarkers m) {
    return m == SOFMarkers::LosslessHuffman || m == SOFMarkers::LosslessArithmetic;
}

/// Port of `SOFMarkers::is_progressive`.
inline bool sof_is_progressive(SOFMarkers m) {
    return m == SOFMarkers::ProgressiveDctHuffman || m == SOFMarkers::ProgressiveDctArithmetic;
}

/// Port of `SOFMarkers::from_int`.
std::optional<SOFMarkers> sof_from_int(uint16_t v);

/// Port of `calculate_padded_width`.
size_t calculate_padded_width(size_t actual_width, const SampleRatios& sub_sample);

} // namespace zune_jpeg
