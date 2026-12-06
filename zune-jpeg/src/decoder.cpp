// Port of zune-jpeg-0.5.15/src/decoder.rs (the header-driven part).

#include "decoder.hpp"

#include "mcu.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

std::optional<uint16_t> get_u16_be_err(zune_core::ZCursor& s) {
    const uint8_t* p = nullptr;
    if (!s.read_const_bytes(&p, 2)) return std::nullopt;
    return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

std::optional<uint8_t> read_u8_err(zune_core::ZCursor& s) {
    const uint8_t* p = nullptr;
    if (!s.read_const_bytes(&p, 1)) return std::nullopt;
    return p[0];
}

/// Port of the `UnsupportedSchemes::from_int` → `DecodeErrors::Unsupported` path.
std::optional<DecodeErrors> unsupported_sof(uint8_t v) {
    const uint16_t code = uint16_t((uint16_t(0xff) << 8) | uint16_t(v));
    switch (code) {
        case START_OF_FRAME_PROG_DCT_AR:
            return DecodeErrors::unsupported(
                "The library cannot yet decode images encoded with Progressive DCT Arithmetic "
                "scheme");
        case START_OF_FRAME_LOS_SEQ:
            return DecodeErrors::unsupported(
                "The library cannot yet decode images encoded with Lossless Huffman encoding "
                "scheme");
        case START_OF_FRAME_LOS_SEQ_AR:
            return DecodeErrors::unsupported(
                "The library cannot yet decode images encoded with Lossless Arithmetic encoding "
                "scheme");
        case START_OF_FRAME_EXT_SEQ:
            return DecodeErrors::unsupported(
                "The library cannot yet decode images encoded using Extended Sequential Huffman "
                "encoding scheme yet.");
        case START_OF_FRAME_EXT_AR:
            return DecodeErrors::unsupported(
                "The library cannot yet decode Images Encoded with Extended Sequential DCT "
                "Arithmetic scheme");
        default: return std::nullopt;
    }
}

} // namespace

// Port of `JpegDecoder::parse_marker_inner`.
std::optional<Marker> parse_marker_inner(JpegDecoder& d, Marker m, DecodeErrors* err) {
    switch (m.kind) {
        case Marker::Kind::SOF: {
            if (m.value <= 2) {
                // SOF(0)/SOF(1) are both treated as baseline; SOF(2) is progressive.
                SOFMarkers marker;
                if (m.value == 0 || m.value == 1) {
                    marker = SOFMarkers::BaselineDct;
                } else {
                    d.is_progressive = true;
                    marker = SOFMarkers::ProgressiveDctHuffman;
                }
                if (!parse_start_of_frame(marker, d, err)) return std::nullopt;
                return m;
            }
            // Start-of-frame variants that are not supported.
            auto unsup = unsupported_sof(m.value);
            if (unsup) {
                set_err(err, std::move(*unsup));
            } else {
                set_err(err, DecodeErrors::format("Unsupported image format"));
            }
            return std::nullopt;
        }

        case Marker::Kind::APP: {
            if (m.value == 0) {
                const auto length_opt = get_u16_be_err(d.stream);
                if (!length_opt) {
                    set_err(err, DecodeErrors::format("Unexpected end of stream in APP0"));
                    return std::nullopt;
                }
                uint16_t length = *length_opt;
                if (length < 2) {
                    set_err(err, DecodeErrors::format("Found a marker with invalid length:" +
                                                      std::to_string(length)));
                    return std::nullopt;
                }
                if (length > 5) {
                    const uint8_t* buf = nullptr;
                    if (!d.stream.read_const_bytes(&buf, 5)) {
                        set_err(err, DecodeErrors::format("Unexpected end of stream in APP0"));
                        return std::nullopt;
                    }
                    const bool is_avi1 = buf[0] == 'A' && buf[1] == 'V' && buf[2] == 'I' &&
                                         buf[3] == '1' && buf[4] == 0;
                    if (is_avi1) d.is_mjpeg = true;
                    length = uint16_t(length - 5);
                }
                d.stream.skip(length >= 2 ? size_t(length - 2) : 0);
                return m;
            }
            if (m.value == 14) {
                if (!parse_app14(d, err)) return std::nullopt;
                return m;
            }
            // APP(1)/APP(2) (EXIF/XMP) and other APPn segments are metadata only;
            // skip their payload. The corpus JPEG has only APP0.
            {
                const auto length_opt = get_u16_be_err(d.stream);
                if (!length_opt) {
                    char buf[64];
                    std::snprintf(buf, sizeof(buf), "Unexpected end of stream in APP%u",
                                  unsigned(m.value));
                    set_err(err, DecodeErrors::format(buf));
                    return std::nullopt;
                }
                d.stream.skip(*length_opt >= 2 ? size_t(*length_opt - 2) : 0);
                return m;
            }
        }

        case Marker::Kind::DQT:
            if (!parse_dqt(d, err)) return std::nullopt;
            return m;

        case Marker::Kind::DHT:
            if (!parse_huffman(d, err)) return std::nullopt;
            return m;

        case Marker::Kind::SOS:
            if (!parse_sos(d, err)) return std::nullopt;
            return m;

        case Marker::Kind::EOI:
            set_err(err, DecodeErrors::format("Premature End of image"));
            return std::nullopt;

        case Marker::Kind::DAC:
        case Marker::Kind::DNL:
            set_err(err, DecodeErrors::format("Parsing of the following header is not supported,"
                                              " cannot continue"));
            return std::nullopt;

        case Marker::Kind::DRI: {
            const auto len = get_u16_be_err(d.stream);
            if (!len) {
                set_err(err, DecodeErrors::format("Unexpected end of stream in DRI"));
                return std::nullopt;
            }
            if (*len != 4) {
                set_err(err, DecodeErrors::format("Bad DRI length, Corrupt JPEG"));
                return std::nullopt;
            }
            const auto interval = get_u16_be_err(d.stream);
            if (!interval) {
                set_err(err, DecodeErrors::format("Unexpected end of stream in DRI"));
                return std::nullopt;
            }
            d.restart_interval = size_t(*interval);
            d.todo = d.restart_interval;
            return m;
        }

        case Marker::Kind::COM:
        case Marker::Kind::SOI:
        case Marker::Kind::RST:
        case Marker::Kind::UNKNOWN:
        default: {
            // Skip the segment payload for markers we do not interpret.
            if (m.kind == Marker::Kind::UNKNOWN || m.kind == Marker::Kind::COM) {
                const auto length_opt = get_u16_be_err(d.stream);
                if (!length_opt) {
                    set_err(err, DecodeErrors::format("Unexpected end of stream"));
                    return std::nullopt;
                }
                d.stream.skip(*length_opt >= 2 ? size_t(*length_opt - 2) : 0);
            }
            return m;
        }
    }
}

std::optional<std::vector<uint8_t>> JpegDecoder::decode(DecodeErrors* err) {
    // Port of `JpegDecoder::decode`: decode the headers, size the output from the
    // requested colourspace, then run the matching scan loop.
    if (!decode_headers(err)) return std::nullopt;

    const size_t size = size_t(info.width) * size_t(info.height) *
                        size_t(options.jpeg_get_out_colorspace().num_components());
    std::vector<uint8_t> out(size, 0);

    if (is_progressive) {
        if (!decode_mcu_ycbcr_progressive(*this, out.data(), out.size(), err)) {
            return std::nullopt;
        }
    } else {
        if (!decode_mcu_ycbcr_baseline(*this, out.data(), out.size(), err)) {
            return std::nullopt;
        }
    }
    return out;
}

std::optional<bool> JpegDecoder::decode_headers(DecodeErrors* err) {
    // The first two bytes must be the SOI marker.
    const auto magic_opt = get_u16_be_err(stream);
    if (!magic_opt) {
        set_err(err, DecodeErrors::illegal_magic_bytes(0));
        return std::nullopt;
    }
    if (*magic_opt != 0xffd8) {
        set_err(err, DecodeErrors::illegal_magic_bytes(*magic_opt));
        return std::nullopt;
    }

    uint8_t last_byte = 0;
    size_t bytes_before_marker = 0;

    for (;;) {
        const auto m_opt = read_u8_err(stream);
        if (!m_opt) {
            set_err(err, DecodeErrors::format("Unexpected end of stream while looking for marker"));
            return std::nullopt;
        }
        uint8_t m = *m_opt;

        // Some images put fill bytes (0xFF) or byte stuffing (0) inside the marker
        // bitstream; skip them and take the real marker byte.
        if ((m == 0xFF || m == 0) && last_byte == 0xFF) {
            while (m == 0xFF || m == 0x0) {
                last_byte = m;
                const auto next = read_u8_err(stream);
                if (!next) {
                    set_err(err, DecodeErrors::format("Unexpected end of stream in marker"));
                    return std::nullopt;
                }
                m = *next;
            }
        }

        if (last_byte == 0xFF) {
            const auto marker = Marker::from_u8(m);
            if (marker) {
                if (bytes_before_marker > 3 && options.strict_mode()) {
                    set_err(err, DecodeErrors::format(
                                     "[strict-mode]: Extra bytes between headers"));
                    return std::nullopt;
                }
                bytes_before_marker = 0;

                if (!parse_marker_inner(*this, *marker, err)) return std::nullopt;

                if (marker->kind == Marker::Kind::SOS) {
                    headers_decoded = true;

                    // A 3-component image whose ids spell "RGB" is RGB, not YCbCr.
                    bool is_rgb = components.size() == 3;
                    const char chars[3] = {'R', 'G', 'B'};
                    for (size_t i = 0; is_rgb && i < 3; ++i) {
                        is_rgb = components[i].id == uint8_t(chars[i]);
                    }
                    if (is_rgb) input_colorspace = zune_core::ColorSpace::rgb();
                    return true;
                }
            } else {
                bytes_before_marker = 0;
            }
        } else {
            ++bytes_before_marker;
        }
        last_byte = m;
    }
}

} // namespace zune_jpeg
