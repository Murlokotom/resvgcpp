// Port of fontdb-0.24.0/src/ttf_parser/mod.rs

#include "ttf_parser/mod.hpp"

#include <algorithm>

namespace fontdb::ttf_parser {

namespace {

std::optional<Magic> parse_magic(std::span<const uint8_t> d) {
    if (d.size() < 4) return std::nullopt;
    const uint32_t v = (uint32_t(d[0]) << 24) | (uint32_t(d[1]) << 16) | (uint32_t(d[2]) << 8) |
                       uint32_t(d[3]);
    if (v == 0x00010000 || v == 0x74727565) return Magic::TrueType;
    if (v == 0x4F54544F) return Magic::OpenType;
    if (v == 0x74746366) return Magic::FontCollection;
    return std::nullopt;
}

} // namespace

std::optional<RawFace> RawFace::parse(std::span<const uint8_t> font_data, uint32_t index) {
    // Port of `RawFace::parse`.
    Stream s(font_data);

    auto raw_magic = s.read_bytes(4);
    if (!raw_magic) return std::nullopt;
    auto magic = parse_magic(*raw_magic);
    if (!magic) return std::nullopt;

    if (*magic == Magic::FontCollection) {
        if (!s.read_bytes(4)) return std::nullopt; // version
        auto number_of_faces = s.read_u32();
        if (!number_of_faces) return std::nullopt;

        // `read_array32::<Offset32>`: each entry is 4 bytes.
        auto offsets = s.read_bytes(size_t(*number_of_faces) * 4);
        if (!offsets) return std::nullopt;

        if (index >= *number_of_faces) return std::nullopt; // FaceIndexOutOfBounds
        const auto* o = offsets->data() + size_t(index) * 4;
        const size_t face_offset_abs =
            (size_t(o[0]) << 24) | (size_t(o[1]) << 16) | (size_t(o[2]) << 8) | size_t(o[3]);
        // Face offset is from the start of the font data.
        const size_t current = s.offset();
        if (face_offset_abs < current) return std::nullopt;
        if (!s.advance_checked(face_offset_abs - current)) return std::nullopt;

        // Read **face** magic; a face in a collection cannot be a collection.
        auto face_magic_raw = s.read_bytes(4);
        if (!face_magic_raw) return std::nullopt;
        auto face_magic = parse_magic(*face_magic_raw);
        if (!face_magic || *face_magic == Magic::FontCollection) return std::nullopt;
    } else {
        // A regular font is treated as a one-element collection.
        if (index != 0) return std::nullopt;
    }

    auto num_tables = s.read_u16();
    if (!num_tables) return std::nullopt;
    s.advance(6); // searchRange + entrySelector + rangeShift

    auto records_raw = s.read_bytes(size_t(*num_tables) * 16);
    if (!records_raw) return std::nullopt;

    RawFace face;
    face.data = font_data;
    face.records_.reserve(*num_tables);
    for (size_t i = 0; i < *num_tables; ++i) {
        const auto* r = records_raw->data() + i * 16;
        TableRecord rec;
        rec.tag = Tag{(uint32_t(r[0]) << 24) | (uint32_t(r[1]) << 16) | (uint32_t(r[2]) << 8) |
                      uint32_t(r[3])};
        rec.offset = (uint32_t(r[8]) << 24) | (uint32_t(r[9]) << 16) | (uint32_t(r[10]) << 8) |
                     uint32_t(r[11]);
        rec.length = (uint32_t(r[12]) << 24) | (uint32_t(r[13]) << 16) | (uint32_t(r[14]) << 8) |
                     uint32_t(r[15]);
        face.records_.push_back(rec);
    }
    return face;
}

std::optional<std::span<const uint8_t>> RawFace::table(Tag tag) const {
    // Port of `LazyArray16::binary_search_by` over ascending tags.
    size_t size = records_.size();
    if (size == 0) return std::nullopt;
    size_t base = 0;
    while (size > 1) {
        const size_t half = size / 2;
        const size_t mid = base + half;
        if (mid >= records_.size()) return std::nullopt;
        if (records_[mid].tag > tag) {
            // base stays
        } else {
            base = mid;
        }
        size -= half;
    }
    if (base >= records_.size()) return std::nullopt;
    const auto& rec = records_[base];
    if (!(rec.tag == tag)) return std::nullopt;

    const size_t offset = rec.offset;
    const size_t length = rec.length;
    if (offset > data.size() || length > data.size() - offset) return std::nullopt;
    return data.subspan(offset, length);
}

std::optional<uint32_t> fonts_in_collection(std::span<const uint8_t> data) {
    Stream s(data);
    auto raw = s.read_bytes(4);
    if (!raw) return std::nullopt;
    auto magic = parse_magic(*raw);
    if (!magic || *magic != Magic::FontCollection) return std::nullopt;
    if (!s.read_bytes(4)) return std::nullopt; // version
    return s.read_u32();
}

} // namespace fontdb::ttf_parser
