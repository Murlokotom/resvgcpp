// Port of zune-jpeg-0.5.15/src/mcu.rs (the sequential scan loop) and
// src/mcu_prog.rs (the progressive scan loop).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "decoder.hpp"

namespace zune_jpeg {

/// Port of `DCT_BLOCK` (already defined in bitstream.hpp for the decoder side).
constexpr size_t MCU_DCT_BLOCK = 64;

/// Port of `McuContinuation`.
enum class McuContinuation {
    Ok,
    AnotherSos,
    /// An inter-scan marker (DHT/DQT/DRI/COM/APP) the caller has to parse.
    InterScanMarker,
    Terminate,
};

/// Port of `McuContinuation::InterScanMarker(Marker)`'s payload.
struct McuContinuationResult {
    McuContinuation kind = McuContinuation::Ok;
    Marker marker{};
};

/// Port of `misc::setup_component_params`.
std::optional<bool> setup_component_params(JpegDecoder& img, DecodeErrors* err);

// --- decoder.rs: header/scan helpers shared by both loops -------------------

/// Port of `JpegDecoder::parse_marker_inner`.
std::optional<Marker> parse_marker_inner(JpegDecoder& d, Marker m, DecodeErrors* err);

/// Port of `JpegDecoder::handle_rst`.
std::optional<bool> handle_rst(JpegDecoder& d, BitStream& stream, DecodeErrors* err);

/// Port of `JpegDecoder::handle_rst_main`.
std::optional<bool> handle_rst_main(JpegDecoder& d, BitStream& stream, DecodeErrors* err);

/// Port of `mcu_prog::get_marker`.
std::optional<Marker> get_marker(zune_core::ZCursor& reader, BitStream& stream, DecodeErrors* err);

/// Port of `JpegDecoder::check_tables`.
std::optional<bool> check_tables(const JpegDecoder& d, DecodeErrors* err);

/// Port of `JpegDecoder::reset_params`.
void reset_params(JpegDecoder& d);

/// Port of `JpegDecoder::post_process` (needed by both scan loops).
std::optional<bool> post_process(JpegDecoder& d, uint8_t* pixels, size_t pixels_len, size_t i,
                                 size_t mcu_height, size_t width, size_t padded_width,
                                 size_t* pixels_written, int16_t* scratch, size_t scratch_len,
                                 DecodeErrors* err);

// --- mcu.rs -----------------------------------------------------------------

/// Port of `JpegDecoder::decode_mcu_ycbcr_baseline`.
std::optional<bool> decode_mcu_ycbcr_baseline(JpegDecoder& d, uint8_t* pixels, size_t pixels_len,
                                              DecodeErrors* err);

// --- mcu_prog.rs ------------------------------------------------------------

/// Port of `JpegDecoder::decode_mcu_ycbcr_progressive`.
std::optional<bool> decode_mcu_ycbcr_progressive(JpegDecoder& d, uint8_t* pixels,
                                                 size_t pixels_len, DecodeErrors* err);

} // namespace zune_jpeg
