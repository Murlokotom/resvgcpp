// Port of zune-jpeg-0.5.15/src/misc.rs (the parts the decoder needs).

#include "misc.hpp"

namespace zune_jpeg {

std::optional<SOFMarkers> sof_from_int(uint16_t v) {
    switch (v) {
        case START_OF_FRAME_BASE: return SOFMarkers::BaselineDct;
        case START_OF_FRAME_PROG_DCT: return SOFMarkers::ProgressiveDctHuffman;
        case START_OF_FRAME_PROG_DCT_AR: return SOFMarkers::ProgressiveDctArithmetic;
        case START_OF_FRAME_LOS_SEQ: return SOFMarkers::LosslessHuffman;
        case START_OF_FRAME_LOS_SEQ_AR: return SOFMarkers::LosslessArithmetic;
        case START_OF_FRAME_EXT_SEQ: return SOFMarkers::ExtendedSequentialHuffman;
        case START_OF_FRAME_EXT_AR: return SOFMarkers::ExtendedSequentialDctArithmetic;
        default: return std::nullopt;
    }
}

size_t calculate_padded_width(size_t actual_width, const SampleRatios& sub_sample) {
    switch (sub_sample.kind) {
        case SampleRatios::Kind::None:
        case SampleRatios::Kind::V:
            // None/V sends one MCU row, so this is a simple calculation.
            return ((actual_width + 7) / 8) * 8;
        case SampleRatios::Kind::H:
        case SampleRatios::Kind::HV:
            // Sends two rows, so the width can be expanded by up to 15 more bytes.
            return ((actual_width + 15) / 16) * 16;
        case SampleRatios::Kind::Generic: {
            const size_t h8 = sub_sample.a * 8;
            const size_t span = h8 == 0 ? 1 : h8;
            // Rust: `((actual_width + ((h * 8).saturating_sub(1))) / (h * 8)) * (h * 8)`.
            const size_t bump = h8 == 0 ? 0 : h8 - 1;
            return ((actual_width + bump) / span) * span;
        }
    }
    return ((actual_width + 7) / 8) * 8;
}

} // namespace zune_jpeg
