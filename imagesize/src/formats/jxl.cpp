// Port of imagesize-0.15.0/src/formats/jxl.rs

#include "formats/jxl.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::formats::jxl {

namespace {

/// Rust `reader.take(n)`: a bounded view over the same cursor position.
struct Take {
    Reader* reader;
    size_t remaining;
};

bool take_read_exact(Take& t, uint8_t* out, size_t n) {
    if (t.remaining < n) return false;
    if (!t.reader->read_exact(out, n)) return false;
    t.remaining -= n;
    return true;
}

size_t take_read(Take& t, uint8_t* out, size_t n) {
    size_t k = n < t.remaining ? n : t.remaining;
    size_t got = t.reader->read(out, k);
    t.remaining -= got;
    return got;
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    uint8_t file_header[16] = {};
    size_t header_size = 0;

    if (!reader.seek_start(0)) return std::nullopt;
    if (!reader.read_exact(file_header, 2)) return std::nullopt;

    if (file_header[0] == 0xFF && file_header[1] == 0x0A) {
        // Raw data: Read header directly
        header_size = reader.read(file_header + 2, 14) + 2;
    } else {
        // Container format: Read from a single jxlc box or multiple jxlp boxes
        if (!reader.seek_start(12)) return std::nullopt;

        for (;;) {
            auto tag = util::read_tag(reader);
            if (!tag) return std::nullopt;
            std::string& box_type = tag->first;
            size_t box_size = tag->second;
            size_t box_start = reader.stream_position() - 8;

            // If box_size is 1, the real size is stored in the first 8 bytes of
            // content. If box_size is 0, the box ends at EOF.
            uint64_t box_size64;
            if (box_size == 1) {
                uint8_t buf[8];
                if (!reader.read_exact(buf, 8)) return std::nullopt;
                box_size64 = 0;
                for (int i = 0; i < 8; ++i) box_size64 = (box_size64 << 8) | buf[i];
            } else {
                box_size64 = static_cast<uint64_t>(box_size);
            }

            // `box_start.checked_add(box_size)`
            uint64_t box_end;
            if (box_size64 > UINT64_MAX - box_start) return std::nullopt;
            box_end = static_cast<uint64_t>(box_start) + box_size64;
            size_t box_header_size = reader.stream_position() - box_start;

            if (box_size64 != 0 && box_size64 < box_header_size) return std::nullopt;

            Take box_reader{&reader, box_size64 == 0 ? 16 : static_cast<size_t>(box_size64 - box_header_size)};

            if (box_type == "jxlc") {
                header_size = take_read(box_reader, file_header, 16);
                break;
            }

            // Or it could be stored as part of multiple jxlp boxes
            if (box_type == "jxlp") {
                uint8_t jxlp_index[4];
                if (!take_read_exact(box_reader, jxlp_index, 4)) return std::nullopt;
                header_size += take_read(box_reader, file_header + header_size, 16 - header_size);

                // If jxlp_index has the high bit set to 1, this is the final jxlp box
                if (header_size == 16 || (jxlp_index[0] & 0x80) != 0) break;
            }

            if (box_size64 == 0) break;
            if (!reader.seek_start(box_end)) return std::nullopt;
        }
    }

    if (header_size < 2) return std::nullopt;

    if (!(file_header[0] == 0xFF && file_header[1] == 0x0A)) return std::nullopt;

    // Parse the header data
    uint128_t fh = 0;
    for (int i = 15; i >= 0; --i) fh = (fh << 8) | file_header[i];
    size_t bits_size = 8 * header_size;

    auto is_small_r = util::read_bits(fh, 1, 16, bits_size);
    if (!is_small_r) return std::nullopt;
    bool is_small = *is_small_r != 0;

    auto height_selector_r = util::read_bits(fh, 2, 17, bits_size);
    if (!height_selector_r) return std::nullopt;
    size_t height_selector = *height_selector_r;

    size_t height_bits, height_offset, height_shift;
    if (is_small) {
        height_bits = 5; height_offset = 17; height_shift = 3;
    } else if (height_selector == 0) {
        height_bits = 9; height_offset = 19; height_shift = 0;
    } else if (height_selector == 1) {
        height_bits = 13; height_offset = 19; height_shift = 0;
    } else if (height_selector == 2) {
        height_bits = 18; height_offset = 19; height_shift = 0;
    } else if (height_selector == 3) {
        height_bits = 30; height_offset = 19; height_shift = 0;
    } else {
        height_bits = 0; height_offset = 0; height_shift = 0;
    }

    auto hb = util::read_bits(fh, height_bits, height_offset, bits_size);
    if (!hb) return std::nullopt;
    size_t height = (*hb + 1) << height_shift;

    auto ratio_r = util::read_bits(fh, 3, height_bits + height_offset, bits_size);
    if (!ratio_r) return std::nullopt;
    size_t ratio = *ratio_r;
    auto width_selector_r =
        util::read_bits(fh, 2, height_bits + height_offset + 3, 128);
    if (!width_selector_r) return std::nullopt;
    size_t width_selector = *width_selector_r;

    size_t width_bits, width_offset, width_shift;
    if (is_small) {
        width_bits = 5; width_offset = 25; width_shift = 3;
    } else if (width_selector == 0) {
        width_bits = 9; width_offset = height_bits + height_offset + 5; width_shift = 0;
    } else if (width_selector == 1) {
        width_bits = 13; width_offset = height_bits + height_offset + 5; width_shift = 0;
    } else if (width_selector == 2) {
        width_bits = 18; width_offset = height_bits + height_offset + 5; width_shift = 0;
    } else if (width_selector == 3) {
        width_bits = 30; width_offset = height_bits + height_offset + 5; width_shift = 0;
    } else {
        width_bits = 0; width_offset = 0; width_shift = 0;
    }

    size_t width;
    switch (ratio) {
        case 1: width = height; break;                             // 1:1
        case 2: width = (height / 10) * 12; break;                 // 12:10
        case 3: width = (height / 3) * 4; break;                   // 4:3
        case 4: width = (height / 2) * 3; break;                   // 3:2
        case 5: width = (height / 9) * 16; break;                  // 16:9
        case 6: width = (height / 4) * 5; break;                   // 5:4
        case 7: width = height * 2; break;                         // 2:1
        default: {
            auto wb = util::read_bits(fh, width_bits, width_offset, bits_size);
            if (!wb) return std::nullopt;
            width = (*wb + 1) << width_shift;
        }
    }

    // Extract orientation:
    //     This value overrides the orientation in EXIF metadata
    size_t metadata_offset = ratio == 0 ? width_bits + width_offset
                                        : height_bits + height_offset + 3;

    auto all_default_r = util::read_bits(fh, 1, metadata_offset, bits_size);
    if (!all_default_r) return std::nullopt;
    bool all_default = *all_default_r != 0;

    size_t orientation;
    if (all_default) {
        orientation = 0;
    } else {
        auto extra_fields_r = util::read_bits(fh, 1, metadata_offset + 1, bits_size);
        if (!extra_fields_r) return std::nullopt;
        bool extra_fields = *extra_fields_r != 0;
        if (!extra_fields) {
            orientation = 0;
        } else {
            auto o = util::read_bits(fh, 3, metadata_offset + 2, bits_size);
            if (!o) return std::nullopt;
            orientation = *o;
        }
    }

    if (orientation < 4) {
        return ImageSize{width, height};
    }
    return ImageSize{height, width};
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kContainer[] = {0x00, 0x00, 0x00, 0x0C, 'J',  'X',  'L',
                                             ' ',  0x0D, 0x0A, 0x87, 0x0A};
    if (header.size() >= 2 && header[0] == 0xFF && header[1] == 0x0A) return true;
    return header.size() >= 12 && std::memcmp(header.data(), kContainer, 12) == 0;
}

} // namespace imagesize::formats::jxl
