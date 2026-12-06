// Port of zune-jpeg-0.5.15/src/decoder.rs (header parsing).

#include "decoder.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace zune_jpeg {

namespace {

inline void set_err(DecodeErrors* err, DecodeErrors e) {
    if (err) *err = std::move(e);
}

/// Reads a big-endian `u16`, erroring at EOF like `get_u16_be_err`.
std::optional<uint16_t> get_u16_be_err(zune_core::ZCursor& s) {
    const uint8_t* p = nullptr;
    if (!s.read_const_bytes(&p, 2)) return std::nullopt;
    return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

/// Port of `get_u16_be` (non-erroring variant): reads past the end as zeroes.
uint16_t get_u16_be(zune_core::ZCursor& s) {
    const uint8_t a = s.read_byte_no_error();
    const uint8_t b = s.read_byte_no_error();
    return uint16_t((uint16_t(a) << 8) | uint16_t(b));
}

/// Port of `read_u8_err`.
std::optional<uint8_t> read_u8_err(zune_core::ZCursor& s) {
    const uint8_t* p = nullptr;
    if (!s.read_const_bytes(&p, 1)) return std::nullopt;
    return p[0];
}

/// Port of `read_u8` (non-erroring).
uint8_t read_u8(zune_core::ZCursor& s) { return s.read_byte_no_error(); }

/// Port of `peek_at`: the next `n` bytes without consuming them.
std::optional<std::vector<uint8_t>> peek_at(zune_core::ZCursor& s, size_t n) {
    const size_t save = s.position();
    std::vector<uint8_t> out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) out.push_back(s.read_byte_no_error());
    s.seek_start(save);
    return out;
}

} // namespace

// --- headers.rs -------------------------------------------------------------

std::optional<bool> parse_huffman(JpegDecoder& decoder, DecodeErrors* err) {
    const auto len_raw = get_u16_be_err(decoder.stream);
    if (!len_raw) {
        set_err(err, DecodeErrors::format("Invalid Huffman length in image"));
        return std::nullopt;
    }
    if (*len_raw < 2) {
        set_err(err, DecodeErrors::format("Invalid Huffman length in image"));
        return std::nullopt;
    }
    int32_t dht_length = int32_t(*len_raw - 2);

    while (dht_length > 16) {
        const auto ht_info_opt = read_u8_err(decoder.stream);
        if (!ht_info_opt) {
            set_err(err, DecodeErrors::format("Unexpected end of stream in DHT"));
            return std::nullopt;
        }
        const uint8_t ht_info = *ht_info_opt;
        // The high nibble selects DC (0) or AC (1).
        const uint8_t dc_or_ac = (ht_info >> 4) & 0xF;
        const size_t index = size_t(ht_info & 0xF);

        if (index >= MAX_COMPONENTS) {
            set_err(err, DecodeErrors::huffman_decode("Invalid DHT index " +
                                                      std::to_string(index) +
                                                      ", expected between 0 and 3"));
            return std::nullopt;
        }
        if (dc_or_ac > 1) {
            set_err(err, DecodeErrors::huffman_decode("Invalid DHT position " +
                                                      std::to_string(dc_or_ac) +
                                                      ", should be 0 or 1"));
            return std::nullopt;
        }

        // Read the 16 code-length counts into `num_symbols[1..17]`.
        const uint8_t* counts = nullptr;
        if (!decoder.stream.read_const_bytes(&counts, 16)) {
            set_err(err, DecodeErrors::format("Unexpected end of stream in DHT"));
            return std::nullopt;
        }
        std::array<uint8_t, 17> num_symbols{};
        for (size_t i = 0; i < 16; ++i) num_symbols[i + 1] = counts[i];

        dht_length -= 1 + 16;

        int32_t symbols_sum = 0;
        for (size_t i = 0; i < 17; ++i) symbols_sum += int32_t(num_symbols[i]);

        if (symbols_sum > 256) {
            set_err(err, DecodeErrors::format(
                             "Encountered Huffman table with excessive length in DHT"));
            return std::nullopt;
        }
        if (symbols_sum > dht_length) {
            set_err(err, DecodeErrors::huffman_decode(
                             "Excessive Huffman table of length " + std::to_string(symbols_sum) +
                             " found when header length is " + std::to_string(dht_length)));
            return std::nullopt;
        }
        dht_length -= symbols_sum;

        std::array<uint8_t, 256> symbols{};
        const uint8_t* syms = nullptr;
        if (symbols_sum > 0) {
            if (!decoder.stream.read_const_bytes(&syms, size_t(symbols_sum))) {
                set_err(err, DecodeErrors::format("Unexpected end of stream in DHT"));
                return std::nullopt;
            }
            std::memcpy(symbols.data(), syms, size_t(symbols_sum));
        }

        const bool is_dc = dc_or_ac == 0;
        auto table = HuffmanTable::new_table(num_symbols, symbols, is_dc, decoder.is_progressive,
                                             err);
        if (!table) return std::nullopt;
        if (is_dc) {
            decoder.dc_huffman_tables[index] = std::move(*table);
        } else {
            decoder.ac_huffman_tables[index] = std::move(*table);
        }
    }

    if (dht_length > 0) {
        set_err(err, DecodeErrors::format("Bogus Huffman table definition"));
        return std::nullopt;
    }
    return true;
}

namespace {

/// Port of `headers::un_zig_zag`.
template <typename T>
std::array<int32_t, 64> un_zig_zag(const T (&a)[64]) {
    std::array<int32_t, 64> output{};
    for (size_t i = 0; i < 64; ++i) output[UN_ZIGZAG[i]] = int32_t(a[i]);
    return output;
}

} // namespace

std::optional<bool> parse_dqt(JpegDecoder& img, DecodeErrors* err) {
    const auto len_raw = get_u16_be_err(img.stream);
    if (!len_raw || *len_raw < 2) {
        set_err(err, DecodeErrors::format("Invalid DQT length. Length should be greater than 2"));
        return std::nullopt;
    }
    uint16_t qt_length = uint16_t(*len_raw - 2);

    // A single DQT header may carry several quantization tables.
    while (qt_length > 0) {
        const auto qt_info_opt = read_u8_err(img.stream);
        if (!qt_info_opt) {
            set_err(err, DecodeErrors::format("Unexpected end of stream in DQT"));
            return std::nullopt;
        }
        const uint8_t qt_info = *qt_info_opt;
        const size_t precision = size_t(qt_info >> 4);
        const size_t table_position = size_t(qt_info & 0x0f);
        const size_t precision_value = 64 * (precision + 1);

        if (uint16_t(precision_value + 1) > qt_length) {
            set_err(err, DecodeErrors::dqt_error(
                             "Invalid QT table bytes left :" + std::to_string(qt_length) +
                             ". Too small to construct a valid qt table which should be " +
                             std::to_string(precision_value + 1) + " long"));
            return std::nullopt;
        }

        std::array<int32_t, 64> dct_table{};
        if (precision == 0) {
            const uint8_t* vals = nullptr;
            if (!img.stream.read_const_bytes(&vals, 64)) {
                set_err(err, DecodeErrors::dqt_error("Unexpected end of stream in DQT"));
                return std::nullopt;
            }
            uint8_t qt_values[64];
            std::memcpy(qt_values, vals, 64);
            qt_length = uint16_t(qt_length - (uint16_t(precision_value) + 1));
            dct_table = un_zig_zag(qt_values);
        } else if (precision == 1) {
            uint16_t qt_values[64];
            for (size_t i = 0; i < 64; ++i) {
                const auto v = get_u16_be_err(img.stream);
                if (!v) {
                    set_err(err, DecodeErrors::dqt_error("Unexpected end of stream in DQT"));
                    return std::nullopt;
                }
                qt_values[i] = *v;
            }
            qt_length = uint16_t(qt_length - (uint16_t(precision_value) + 1));
            dct_table = un_zig_zag(qt_values);
        } else {
            set_err(err, DecodeErrors::dqt_error("Expected QT precision value of either 0 or 1"));
            return std::nullopt;
        }

        if (table_position >= MAX_COMPONENTS) {
            set_err(err, DecodeErrors::dqt_error("Too large table position for QT :" +
                                                 std::to_string(table_position) +
                                                 ", expected between 0 and 3"));
            return std::nullopt;
        }
        img.qt_tables[table_position] = dct_table;
    }
    return true;
}

std::optional<bool> parse_start_of_frame(SOFMarkers sof, JpegDecoder& img, DecodeErrors* err) {
    if (img.seen_sof) {
        set_err(err, DecodeErrors::sof_error("Two Start of Frame Markers"));
        return std::nullopt;
    }

    const auto length_opt = get_u16_be_err(img.stream);
    if (!length_opt) {
        set_err(err, DecodeErrors::sof_error("Unexpected end of stream in SOF"));
        return std::nullopt;
    }
    const uint16_t length = *length_opt;

    // Usually 8; 12 and 16 exist but only 8-bit images are supported.
    const auto dt_precision_opt = read_u8_err(img.stream);
    if (!dt_precision_opt) {
        set_err(err, DecodeErrors::sof_error("Unexpected end of stream in SOF"));
        return std::nullopt;
    }
    const uint8_t dt_precision = *dt_precision_opt;
    if (dt_precision != 8) {
        set_err(err, DecodeErrors::sof_error(
                         "The library can only parse 8-bit images, the image has " +
                         std::to_string(dt_precision) + " bits of precision"));
        return std::nullopt;
    }
    img.info.set_density(dt_precision);

    const auto height_opt = get_u16_be_err(img.stream);
    const auto width_opt = get_u16_be_err(img.stream);
    if (!height_opt || !width_opt) {
        set_err(err, DecodeErrors::sof_error("Unexpected end of stream in SOF"));
        return std::nullopt;
    }
    const uint16_t img_height = *height_opt;
    const uint16_t img_width = *width_opt;
    img.info.set_height(img_height);
    img.info.set_width(img_width);

    if (size_t(img_width) > img.options.max_width_get()) {
        set_err(err, DecodeErrors::format("Image width " + std::to_string(img_width) +
                                          " greater than width limit " +
                                          std::to_string(img.options.max_width_get())));
        return std::nullopt;
    }
    if (size_t(img_height) > img.options.max_height_get()) {
        set_err(err, DecodeErrors::format("Image height " + std::to_string(img_height) +
                                          " greater than height limit " +
                                          std::to_string(img.options.max_height_get())));
        return std::nullopt;
    }
    if (img_width == 0 || img_height == 0) {
        set_err(err, DecodeErrors::zero_error());
        return std::nullopt;
    }

    const auto num_components_opt = read_u8_err(img.stream);
    if (!num_components_opt) {
        set_err(err, DecodeErrors::sof_error("Unexpected end of stream in SOF"));
        return std::nullopt;
    }
    const uint8_t num_components = *num_components_opt;
    if (num_components == 0) {
        set_err(err, DecodeErrors::sof_error("Number of components cannot be zero."));
        return std::nullopt;
    }

    // `expected = 8 + 3 * num_components`, compared against the segment length.
    const uint16_t expected = uint16_t(8 + 3 * uint16_t(num_components));
    if (length != expected) {
        set_err(err, DecodeErrors::sof_error(
                         "Length of start of frame differs from expected " +
                         std::to_string(expected) + ",value is " + std::to_string(length)));
        return std::nullopt;
    }

    if (num_components == 1) {
        // A single component means a luma-only image.
        img.input_colorspace = zune_core::ColorSpace::luma();
    }
    if (num_components == 4 && img.input_colorspace == zune_core::ColorSpace::ycbcr()) {
        // Four components with the default colourspace means CMYK.
        img.input_colorspace = zune_core::ColorSpace::cmyk();
    }

    img.info.components = num_components;

    std::vector<Components> components;
    components.reserve(size_t(num_components));
    for (uint8_t pos = 0; pos < num_components; ++pos) {
        const uint8_t* temp = nullptr;
        if (!img.stream.read_const_bytes(&temp, 3)) {
            set_err(err, DecodeErrors::sof_error("Unexpected end of stream in SOF"));
            return std::nullopt;
        }
        auto component = Components::from(temp, pos, err);
        if (!component) return std::nullopt;
        components.push_back(std::move(*component));
    }
    img.seen_sof = true;
    img.info.set_sof_marker(sof);
    img.components = std::move(components);

    size_t h_max = 1;
    size_t v_max = 1;
    for (const auto& comp : img.components) {
        if (comp.horizontal_sample > h_max) h_max = comp.horizontal_sample;
        if (comp.vertical_sample > v_max) v_max = comp.vertical_sample;
    }

    if (h_max == 1 && v_max == 1) img.info.sample_ratio = SampleRatios::none();
    else if (h_max == 1 && v_max == 2) img.info.sample_ratio = SampleRatios::v();
    else if (h_max == 2 && v_max == 1) img.info.sample_ratio = SampleRatios::h();
    else if (h_max == 2 && v_max == 2) img.info.sample_ratio = SampleRatios::hv();
    else img.info.sample_ratio = SampleRatios::generic(h_max, v_max);

    return true;
}

std::optional<bool> parse_sos(JpegDecoder& image, DecodeErrors* err) {
    const auto ls_opt = get_u16_be_err(image.stream);
    if (!ls_opt) {
        set_err(err, DecodeErrors::sos_error("Unexpected end of stream in SOS"));
        return std::nullopt;
    }
    const size_t ls = size_t(*ls_opt);

    const auto ns_opt = read_u8_err(image.stream);
    if (!ns_opt) {
        set_err(err, DecodeErrors::sos_error("Unexpected end of stream in SOS"));
        return std::nullopt;
    }
    const uint8_t ns = *ns_opt;

    std::array<int32_t, MAX_COMPONENTS + 1> seen;
    seen.fill(-1);

    image.num_scans = ns;
    const size_t smallest_size = 6 + 2 * size_t(ns);

    if (ls != smallest_size) {
        set_err(err, DecodeErrors::sos_error("Bad SOS length " + std::to_string(ls) +
                                            ",corrupt jpeg"));
        return std::nullopt;
    }
    if (ns < 1 || ns > 4) {
        set_err(err, DecodeErrors::sos_error(
                         "Invalid number of components in start of scan " + std::to_string(ns) +
                         ", expected in range 1..5"));
        return std::nullopt;
    }
    if (image.info.components == 0) {
        set_err(err, DecodeErrors::format(
                         "Error decoding SOF Marker, Number of components cannot be zero."));
        return std::nullopt;
    }

    image.scan_subsampled = false;

    for (uint8_t i = 0; i < ns; ++i) {
        const auto id_opt = read_u8_err(image.stream);
        const auto y_opt = read_u8_err(image.stream);
        if (!id_opt || !y_opt) {
            set_err(err, DecodeErrors::sos_error("Unexpected end of stream in SOS"));
            return std::nullopt;
        }
        const uint8_t id = *id_opt;
        const uint8_t y = *y_opt;

        for (size_t k = 0; k < seen.size(); ++k) {
            if (seen[k] == int32_t(id)) {
                set_err(err, DecodeErrors::sof_error("Duplicate ID " + std::to_string(id) +
                                                    " seen twice in the same component"));
                return std::nullopt;
            }
        }
        seen[size_t(i)] = int32_t(id);

        size_t j = 0;
        while (j < size_t(image.info.components)) {
            if (image.components[j].id == id) break;
            ++j;
        }
        if (j == size_t(image.info.components)) {
            set_err(err, DecodeErrors::sof_error("Invalid component id " + std::to_string(id)));
            return std::nullopt;
        }

        Components& component = image.components[j];
        component.dc_huff_table = size_t((y >> 4) & 0xF);
        component.ac_huff_table = size_t(y & 0xF);
        image.z_order[size_t(i)] = j;

        if (component.vertical_sample != 1 || component.horizontal_sample != 1) {
            image.scan_subsampled = true;
        }
    }

    const auto ss_opt = read_u8_err(image.stream);
    const auto se_opt = read_u8_err(image.stream);
    const auto ah_opt = read_u8_err(image.stream);
    if (!ss_opt || !se_opt || !ah_opt) {
        set_err(err, DecodeErrors::sos_error("Unexpected end of stream in SOS"));
        return std::nullopt;
    }
    image.spec_start = *ss_opt;
    image.spec_end = *se_opt;
    const uint8_t bit_approx = *ah_opt;
    image.succ_high = uint8_t(bit_approx >> 4);

    if (image.spec_end > 63) {
        set_err(err, DecodeErrors::sos_error("Invalid Se parameter " +
                                            std::to_string(image.spec_end) +
                                            ", range should be 0-63"));
        return std::nullopt;
    }
    if (image.spec_start > 63) {
        set_err(err, DecodeErrors::sos_error("Invalid Ss parameter " +
                                            std::to_string(image.spec_start) +
                                            ", range should be 0-63"));
        return std::nullopt;
    }
    if (image.succ_high > 13) {
        set_err(err, DecodeErrors::sos_error("Invalid Ah parameter " +
                                            std::to_string(image.succ_low) +
                                            ", range should be 0-13"));
        return std::nullopt;
    }
    image.succ_low = uint8_t(bit_approx & 0xF);
    if (image.succ_low > 13) {
        set_err(err, DecodeErrors::sos_error("Invalid Al parameter " +
                                            std::to_string(image.succ_low) +
                                            ", range should be 0-13"));
        return std::nullopt;
    }

    // Skip any bytes not read.
    if (smallest_size > ls) image.stream.skip(smallest_size - ls);
    return true;
}

std::optional<bool> parse_app14(JpegDecoder& decoder, DecodeErrors* err) {
    // Skip the length.
    uint16_t length = get_u16_be(decoder.stream);
    if (length < 2) {
        set_err(err, DecodeErrors::format("Too small APP14 length"));
        return std::nullopt;
    }

    const auto magic = peek_at(decoder.stream, 5);
    const bool is_adobe = magic && (*magic == std::vector<uint8_t>{'A', 'd', 'o', 'b', 'e'});
    if (is_adobe) {
        if (length < 14) {
            set_err(err, DecodeErrors::format("Too short of a length for App14 segment"));
            return std::nullopt;
        }
        // Move past the "Adobe" id, then version/flags0/flags1.
        decoder.stream.skip(6);
        decoder.stream.skip(5);
        const uint8_t transform = read_u8(decoder.stream);
        switch (transform) {
            case 0: decoder.input_colorspace = zune_core::ColorSpace::cmyk(); break;
            case 1: decoder.input_colorspace = zune_core::ColorSpace::ycbcr(); break;
            case 2: decoder.input_colorspace = zune_core::ColorSpace::ycck(); break;
            default:
                set_err(err, DecodeErrors::format("Unknown Adobe colorspace " +
                                                  std::to_string(transform)));
                return std::nullopt;
        }
        length = length >= 14 ? uint16_t(length - 14) : 0;
    } else {
        length = length >= 2 ? uint16_t(length - 2) : 0;
    }
    decoder.stream.skip(length);
    return true;
}

} // namespace zune_jpeg
