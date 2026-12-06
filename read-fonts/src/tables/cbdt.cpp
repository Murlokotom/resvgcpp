// Port of read-fonts-0.47.0/src/tables/cblc.rs + cbdt.rs

#include "tables/cbdt.hpp"

#include <cstring>

namespace read_fonts {

namespace {

/// Port of `FontData::read_array::<SmallGlyphMetrics>` (5 bytes).
bool read_small_metrics(const FontData& d, size_t off, SmallGlyphMetrics* out) {
    if (off + 5 > d.len()) return false;
    const auto b = d.bytes();
    out->height = b[off];
    out->width = b[off + 1];
    out->bearing_x = int8_t(b[off + 2]);
    out->bearing_y = int8_t(b[off + 3]);
    out->advance = b[off + 4];
    return true;
}

/// Port of `FontData::read_array::<BigGlyphMetrics>` (8 bytes).
bool read_big_metrics(const FontData& d, size_t off, BigGlyphMetrics* out) {
    if (off + 8 > d.len()) return false;
    const auto b = d.bytes();
    out->height = b[off];
    out->width = b[off + 1];
    out->hori_bearing_x = int8_t(b[off + 2]);
    out->hori_bearing_y = int8_t(b[off + 3]);
    out->hori_advance = b[off + 4];
    out->vert_bearing_x = int8_t(b[off + 5]);
    out->vert_bearing_y = int8_t(b[off + 6]);
    out->vert_advance = b[off + 7];
    return true;
}

/// Port of `BitmapLocation::is_empty` usage in `bitmap_data`.
constexpr size_t BITMAP_SIZE_RECORD_LEN = 48;

} // namespace

std::optional<FontData> BitmapSize::index_subtable_list(const FontData& offset_data,
                                                        const FontData& /*parent*/) const {
    // FreeType ignores the declared `index_subtable_list_size` and bounds reads by
    // the end of the parent table, so the port splits at the offset and keeps the
    // rest.
    const size_t start = index_subtable_list_offset;
    return offset_data.split_off(start);
}

std::optional<BitmapLocation> BitmapSize::location(const FontData& offset_data, uint32_t glyph_id,
                                                   const FontData& parent) const {
    if (glyph_id < start_glyph_index || glyph_id > end_glyph_index) return std::nullopt;

    auto list = index_subtable_list(offset_data, parent);
    if (!list) return std::nullopt;

    // The IndexSubTableArray is a run of 8-byte records, followed by the
    // subtables it points at.
    const size_t array_bytes = size_t(number_of_index_subtables) * 8;
    if (array_bytes > list->len()) return std::nullopt;
    auto array = list->slice(0, array_bytes);
    if (!array) return std::nullopt;

    for (uint32_t rec = 0; rec < number_of_index_subtables; ++rec) {
        const size_t rec_off = size_t(rec) * 8;
        const auto first = array->read_u16(rec_off);
        const auto last = array->read_u16(rec_off + 2);
        const auto add = array->read_u32(rec_off + 4);
        if (!first || !last || !add) continue;
        if (glyph_id < *first || glyph_id > *last) continue;

        auto subtable = list->split_off(*add);
        if (!subtable) continue;

        const auto index_format = subtable->read_u16(0);
        const auto image_format = subtable->read_u16(2);
        const auto image_data_offset = subtable->read_u32(4);
        if (!index_format || !image_format || !image_data_offset) continue;

        const size_t glyph_ix = size_t(glyph_id) - size_t(*first);

        BitmapLocation loc;
        loc.bit_depth = bit_depth;
        loc.format = *image_format;

        switch (*index_format) {
            case 1:
            case 3: {
                // `sbit_offsets` is `num_glyphs + 1` u32 entries, right after the
                // 8-byte subtable header.
                const auto first_off = subtable->read_u32(8 + glyph_ix * 4);
                const auto second_off = subtable->read_u32(8 + (glyph_ix + 1) * 4);
                if (!first_off || !second_off) return std::nullopt;
                const size_t base = *image_data_offset;
                const size_t start = base + *first_off;
                const size_t end = base + *second_off;
                loc.data_offset = start;
                if (end < start) return std::nullopt;
                loc.data_size = end - start;
                break;
            }
            case 2: {
                // uniform image size, big metrics inline
                const auto image_size = subtable->read_u32(8);
                if (!image_size) return std::nullopt;
                loc.data_size = *image_size;
                loc.data_offset = glyph_ix * loc.data_size + size_t(*image_data_offset);
                BigGlyphMetrics big{};
                if (!read_big_metrics(*subtable, 12, &big)) return std::nullopt;
                loc.metrics = big;
                break;
            }
            case 4: {
                // glyph id / offset pairs
                const auto num_glyphs = subtable->read_u32(8);
                if (!num_glyphs) return std::nullopt;
                bool found = false;
                for (uint32_t i = 0; i < *num_glyphs; ++i) {
                    const size_t off = 12 + size_t(i) * 4;
                    const auto g = subtable->read_u16(off);
                    if (!g) break;
                    if (*g == glyph_id) {
                        const auto first_off = subtable->read_u16(off + 2);
                        const auto second_off = subtable->read_u16(off + 6);
                        if (!first_off) break;
                        const size_t base = *image_data_offset;
                        const size_t start = base + *first_off;
                        // The pair's next offset may be past the end for the last glyph.
                        const size_t end = second_off ? base + *second_off
                                                      : base + *first_off + loc.data_size;
                        loc.data_offset = start;
                        if (end >= start) loc.data_size = end - start;
                        found = true;
                        break;
                    }
                }
                if (!found) return std::nullopt;
                break;
            }
            case 5: {
                // glyph ids + a single image size
                const auto image_size = subtable->read_u32(8);
                const auto num_glyphs = subtable->read_u32(12);
                if (!image_size || !num_glyphs) return std::nullopt;
                size_t array_ix = SIZE_MAX;
                for (uint32_t i = 0; i < *num_glyphs; ++i) {
                    const auto g = subtable->read_u16(16 + size_t(i) * 2);
                    if (!g) break;
                    if (*g == glyph_id) {
                        array_ix = size_t(i);
                        break;
                    }
                }
                if (array_ix == SIZE_MAX) return std::nullopt;
                loc.data_size = *image_size;
                loc.data_offset = array_ix * loc.data_size + size_t(*image_data_offset);
                BigGlyphMetrics big{};
                if (!read_big_metrics(*subtable, 16 + size_t(*num_glyphs) * 2, &big)) {
                    return std::nullopt;
                }
                loc.metrics = big;
                break;
            }
            default: continue;
        }
        return loc;
    }
    return std::nullopt;
}

std::optional<Cblc> Cblc::read(FontData data) {
    // version(4) numSizes(4), then `numSizes` 48-byte records.
    const auto num_sizes = data.read_u32(4);
    if (!num_sizes) return std::nullopt;

    Cblc out;
    out.data_ = data;
    out.sizes_.reserve(*num_sizes);
    for (uint32_t i = 0; i < *num_sizes; ++i) {
        const size_t off = 8 + size_t(i) * BITMAP_SIZE_RECORD_LEN;
        const auto arr_off = data.read_u32(off + 0);
        const auto arr_size = data.read_u32(off + 4);
        const auto nsub = data.read_u32(off + 8);
        const auto start = data.read_u16(off + 40);
        const auto end = data.read_u16(off + 42);
        const auto ppemx = data.read_u8(off + 44);
        const auto ppemy = data.read_u8(off + 45);
        const auto depth = data.read_u8(off + 46);
        if (!arr_off || !arr_size || !nsub || !start || !end || !ppemx || !ppemy || !depth) {
            return std::nullopt;
        }
        BitmapSize bs;
        bs.index_subtable_list_offset = *arr_off;
        bs.index_subtable_list_size = *arr_size;
        bs.number_of_index_subtables = *nsub;
        bs.start_glyph_index = *start;
        bs.end_glyph_index = *end;
        bs.ppem_x = *ppemx;
        bs.ppem_y = *ppemy;
        bs.bit_depth = *depth;
        out.sizes_.push_back(bs);
    }
    return out;
}

std::optional<BitmapData> cbdt_data(const FontData& cbdt, const BitmapLocation& location) {
    const size_t start = location.data_offset;
    const size_t end = start + location.data_size;
    auto image_data = cbdt.slice(start, end);
    if (!image_data) return std::nullopt;

    BitmapData out;
    switch (location.format) {
        case 1: {
            // Small metrics, byte-aligned data.
            SmallGlyphMetrics m{};
            if (!read_small_metrics(*image_data, 0, &m)) return std::nullopt;
            const size_t pitch = (size_t(m.width) * location.bit_depth + 7) / 8;
            const size_t need = 5 + pitch * size_t(m.height);
            if (need > image_data->len()) return std::nullopt;
            out.metrics.is_big = false;
            out.metrics.small = m;
            out.content.kind = BitmapContent::Kind::Data;
            out.content.format = BitmapDataFormat::ByteAligned;
            out.content.data = image_data->bytes().data() + 5;
            out.content.len = need - 5;
            return out;
        }
        case 17: {
            // Small metrics, PNG image data.
            SmallGlyphMetrics m{};
            if (!read_small_metrics(*image_data, 0, &m)) return std::nullopt;
            const auto data_len = image_data->read_u32(5);
            if (!data_len) return std::nullopt;
            if (9 + size_t(*data_len) > image_data->len()) return std::nullopt;
            out.metrics.is_big = false;
            out.metrics.small = m;
            out.content.kind = BitmapContent::Kind::Data;
            out.content.format = BitmapDataFormat::Png;
            out.content.data = image_data->bytes().data() + 9;
            out.content.len = *data_len;
            return out;
        }
        case 18: {
            // Big metrics, PNG image data.
            BigGlyphMetrics m{};
            if (!read_big_metrics(*image_data, 0, &m)) return std::nullopt;
            const auto data_len = image_data->read_u32(8);
            if (!data_len) return std::nullopt;
            if (12 + size_t(*data_len) > image_data->len()) return std::nullopt;
            out.metrics.is_big = true;
            out.metrics.big = m;
            out.content.kind = BitmapContent::Kind::Data;
            out.content.format = BitmapDataFormat::Png;
            out.content.data = image_data->bytes().data() + 12;
            out.content.len = *data_len;
            return out;
        }
        case 19: {
            // Metrics in CBLC, PNG image data.
            if (!location.metrics) return std::nullopt;
            const auto data_len = image_data->read_u32(0);
            if (!data_len) return std::nullopt;
            if (4 + size_t(*data_len) > image_data->len()) return std::nullopt;
            out.metrics.is_big = true;
            out.metrics.big = *location.metrics;
            out.content.kind = BitmapContent::Kind::Data;
            out.content.format = BitmapDataFormat::Png;
            out.content.data = image_data->bytes().data() + 4;
            out.content.len = *data_len;
            return out;
        }
        default:
            // Formats the port does not need (and that the corpus never uses).
            return std::nullopt;
    }
}

} // namespace read_fonts
