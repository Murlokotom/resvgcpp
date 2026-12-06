// Port of zune-jpeg-0.5.15/src/decoder.rs (state + the header parsing entry points).

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "bitstream.hpp"
#include "bytestream.hpp"
#include "colorspace.hpp"
#include "components.hpp"
#include "errors.hpp"
#include "huffman.hpp"
#include "misc.hpp"

namespace zune_jpeg {

/// Port of `MAX_DIMENSIONS`.
constexpr size_t MAX_DIMENSIONS = 1 << 14;

/// Port of `ImageInfo`.
struct ImageInfo {
    uint16_t width = 0;
    uint16_t height = 0;
    uint8_t pixel_density = 0;
    uint8_t components = 0;
    /// The start-of-frame marker that defined this image.
    std::optional<SOFMarkers> sof_marker;
    SampleRatios sample_ratio = SampleRatios::none();

    void set_width(uint16_t w) { width = w; }
    void set_height(uint16_t h) { height = h; }
    void set_density(uint8_t d) { pixel_density = d; }
    void set_sof_marker(SOFMarkers m) { sof_marker = m; }
};

/// Port of `JpegDecoder`, restricted to the in-memory `ZCursor` case.
class JpegDecoder {
public:
    zune_core::ZCursor stream;
    zune_core::DecoderOptions options;
    ImageInfo info;

    /// The input colourspace as detected from the frame header and APP segments.
    /// Rust's `JpegDecoder::default()` starts from `ColorSpace::YCbCr` (decoder.rs).
    zune_core::ColorSpace input_colorspace = zune_core::ColorSpace::ycbcr();

    std::array<std::optional<std::array<int32_t, 64>>, MAX_COMPONENTS> qt_tables;
    std::array<std::optional<HuffmanTable>, MAX_COMPONENTS> dc_huffman_tables;
    std::array<std::optional<HuffmanTable>, MAX_COMPONENTS> ac_huffman_tables;

    std::vector<Components> components;
    /// MCU index -> component index for the current scan.
    std::array<size_t, MAX_COMPONENTS + 1> z_order{};

    size_t h_max = 0;
    size_t v_max = 0;
    size_t mcu_width = 0;
    size_t mcu_height = 0;
    size_t mcu_x = 0;
    size_t mcu_y = 0;
    bool is_interleaved = false;
    /// Port of the `coeff` field: how many output rows one MCU pass writes.
    size_t coeff = 1;

    bool headers_decoded = false;
    /// Restart interval from DRI, and how many MCUs remain until the next restart.
    size_t restart_interval = 0;
    size_t todo = 0;

    bool seen_sof = false;
    bool is_progressive = false;
    bool is_mjpeg = false;
    bool seen_eoi = false;

    uint8_t num_scans = 0;
    bool scan_subsampled = false;
    uint8_t spec_start = 0;
    uint8_t spec_end = 0;
    uint8_t succ_high = 0;
    uint8_t succ_low = 0;

    /// Port of `JpegDecoder::new_with_options` for an in-memory buffer.
    JpegDecoder(const uint8_t* data, size_t len, zune_core::DecoderOptions opts)
        : stream(data, len), options(opts) {}

    /// Port of `JpegDecoder::width`.
    uint16_t width() const { return info.width; }
    /// Port of `JpegDecoder::height`.
    uint16_t height() const { return info.height; }

    /// Port of `JpegDecoder::decode_headers`.
    std::optional<bool> decode_headers(DecodeErrors* err = nullptr);

    /// Port of `JpegDecoder::decode`.
    std::optional<std::vector<uint8_t>> decode(DecodeErrors* err = nullptr);

    /// Port of `JpegDecoder::set_upsampling`.
    void set_upsampling();
};

// --- headers.rs -------------------------------------------------------------

/// Port of `headers::parse_huffman`.
std::optional<bool> parse_huffman(JpegDecoder& decoder, DecodeErrors* err);

/// Port of `headers::parse_dqt`.
std::optional<bool> parse_dqt(JpegDecoder& img, DecodeErrors* err);

/// Port of `headers::parse_start_of_frame`.
std::optional<bool> parse_start_of_frame(SOFMarkers sof, JpegDecoder& img, DecodeErrors* err);

/// Port of `headers::parse_sos`.
std::optional<bool> parse_sos(JpegDecoder& image, DecodeErrors* err);

/// Port of `headers::parse_app14`.
std::optional<bool> parse_app14(JpegDecoder& decoder, DecodeErrors* err);

} // namespace zune_jpeg
