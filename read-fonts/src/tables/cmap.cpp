// Port of read-fonts-0.47.0/src/tables/cmap.rs (+
// generated/generated_cmap.rs).
#include "tables/cmap.hpp"

#include <algorithm>

namespace read_fonts::tables::cmap {

namespace {

constexpr types::GlyphId NOTDEF = types::GlyphId::new_glyph(0);

/// Port of `transforms::half`.
constexpr size_t half_u16(uint16_t v) { return size_t(v) / 2; }

} // namespace

namespace detail {

/// Port of `FontData::read_array` over a byte range: out of bounds or a length
/// that is not a multiple of the element size reads as an empty array, which is
/// what `unwrap_or_default` gives every array accessor.
template <typename T, typename Read>
std::vector<T> read_array(const FontData& data, size_t start, size_t end, size_t elem_size,
                          Read read) {
    std::vector<T> out;
    if (start > data.len() || end > data.len() || end < start) return out;
    const size_t len = end - start;
    if (elem_size == 0 || len % elem_size != 0) return out;
    const auto bytes = data.bytes();
    const size_t count = len / elem_size;
    out.reserve(count);
    for (size_t i = 0; i < count; ++i) out.push_back(read(bytes, start + i * elem_size));
    return out;
}

inline std::vector<uint16_t> read_u16_array(const FontData& data, size_t start, size_t end) {
    return read_array<uint16_t>(
        data, start, end, 2,
        [](std::span<const uint8_t> b, size_t at) { return be_u16(b, at).value_or(0); });
}

inline std::vector<int16_t> read_i16_array(const FontData& data, size_t start, size_t end) {
    return read_array<int16_t>(
        data, start, end, 2,
        [](std::span<const uint8_t> b, size_t at) { return be_i16(b, at).value_or(0); });
}

/// Port of `Uint24`.
inline std::optional<uint32_t> read_u24(std::span<const uint8_t> d, size_t off) {
    if (off > d.size() || d.size() - off < 3) return std::nullopt;
    return (uint32_t(d[off]) << 16) | (uint32_t(d[off + 1]) << 8) | uint32_t(d[off + 2]);
}

} // namespace detail

namespace {

std::vector<uint8_t> read_u8_array(const FontData& data, size_t start, size_t count) {
    std::vector<uint8_t> out;
    if (start > data.len() || data.len() - start < count) return out;
    const auto bytes = data.bytes();
    out.assign(bytes.begin() + ptrdiff_t(start), bytes.begin() + ptrdiff_t(start + count));
    return out;
}

/// Port of `Cmap4::find_segment` + `lookup_glyph_id` shared state.
struct Cmap4Segment {
    size_t index = 0;
    uint16_t start_code = 0;
};

struct Cmap4Arrays {
    std::vector<uint16_t> end_code;
    std::vector<uint16_t> start_code;
    std::vector<int16_t> id_delta;
    std::vector<uint16_t> id_range_offsets;
    std::vector<uint16_t> glyph_id_array;
};

Cmap4Arrays cmap4_arrays(const FontData& data) {
    Cmap4Arrays a;
    const uint16_t seg_count_x2 = *data.read_u16(6);
    const size_t n = half_u16(seg_count_x2);
    // format(2) length(2) language(2) segCountX2(2) searchRange(2)
    // entrySelector(2) rangeShift(2) = 14
    size_t pos = 14;
    a.end_code = detail::read_u16_array(data, pos, pos + n * 2);
    pos += n * 2;
    pos += 2; // reservedPad
    a.start_code = detail::read_u16_array(data, pos, pos + n * 2);
    pos += n * 2;
    a.id_delta = detail::read_i16_array(data, pos, pos + n * 2);
    pos += n * 2;
    a.id_range_offsets = detail::read_u16_array(data, pos, pos + n * 2);
    pos += n * 2;
    // `glyph_id_array_byte_range`: the rest of the table, floored to u16.
    const size_t end = pos + (data.len() - pos) / 2 * 2;
    a.glyph_id_array = detail::read_u16_array(data, pos, end);
    return a;
}

/// Port of `Cmap4::find_segment`.
std::optional<Cmap4Segment> cmap4_find_segment(const Cmap4Arrays& a, uint16_t codepoint) {
    size_t lo = 0;
    size_t hi = a.end_code.size();
    uint16_t first = 0;
    uint16_t last = 0xFFFF;
    while (lo < hi) {
        const size_t i = (lo + hi) / 2;
        if (i >= a.start_code.size() || i >= a.end_code.size()) return std::nullopt;
        const uint16_t start_code = a.start_code[i];
        const uint16_t end_code = a.end_code[i];
        if (codepoint < start_code) {
            hi = i;
            last = std::min<uint16_t>(last, uint16_t(start_code == 0 ? 0 : start_code - 1));
        } else if (codepoint > end_code) {
            lo = i + 1;
            first = std::max<uint16_t>(first, uint16_t(end_code == 0xFFFF ? 0xFFFF : end_code + 1));
        } else {
            return Cmap4Segment{i, start_code};
        }
    }
    return std::nullopt;
}

/// Port of `Cmap4::lookup_glyph_id`.
std::optional<types::GlyphId> cmap4_lookup(const Cmap4Arrays& a, uint16_t codepoint, size_t index,
                                          uint16_t start_code) {
    if (index >= a.id_delta.size() || index >= a.id_range_offsets.size()) return std::nullopt;
    const int32_t delta = a.id_delta[index];
    const size_t range_offset = a.id_range_offsets[index];
    if (range_offset == 0) {
        return types::GlyphId::new_glyph(uint16_t(uint32_t(codepoint) + uint32_t(delta)));
    }
    const size_t adjusted = range_offset / 2 + size_t(uint16_t(codepoint - start_code));
    const size_t base = a.id_range_offsets.size() - index;
    if (adjusted < base) return std::nullopt; // checked_sub
    const size_t offset = adjusted - base;
    if (offset >= a.glyph_id_array.size()) return std::nullopt;
    const uint16_t gid = a.glyph_id_array[offset];
    if (gid == 0) return std::nullopt;
    return types::GlyphId::new_glyph(uint16_t(uint32_t(gid) + uint32_t(delta)));
}

/// Port of a `SequentialMapGroup` / `ConstantMapGroup` (same layout).
struct MapGroup {
    uint32_t start_char_code = 0;
    uint32_t end_char_code = 0;
    uint32_t ref_glyph_id = 0;
};

std::vector<MapGroup> read_groups(const FontData& data, uint32_t num_groups, size_t start) {
    std::vector<MapGroup> out;
    const size_t count = size_t(num_groups);
    const size_t end = start + count * 12;
    if (start > data.len() || end > data.len()) return out;
    out.reserve(count);
    const auto bytes = data.bytes();
    for (size_t i = 0; i < count; ++i) {
        const size_t at = start + i * 12;
        out.push_back(MapGroup{be_u32(bytes, at).value_or(0), be_u32(bytes, at + 4).value_or(0),
                               be_u32(bytes, at + 8).value_or(0)});
    }
    return out;
}

/// Port of `cmap1213_find_group`.
std::optional<size_t> cmap1213_find_group(const std::vector<MapGroup>& groups, uint32_t codepoint) {
    size_t lo = 0;
    size_t hi = groups.size();
    while (lo < hi) {
        const size_t i = (lo + hi) / 2;
        const auto& g = groups[i];
        if (codepoint < g.start_char_code) {
            hi = i;
        } else if (codepoint > g.end_char_code) {
            lo = i + 1;
        } else {
            return i;
        }
    }
    return std::nullopt;
}

/// Port of `MapVariant` payload of `UvsSubtable::non_default_uvs`.
struct NonDefaultUvs {
    size_t record_len = 5;
    std::vector<std::pair<uint32_t, types::GlyphId>> mappings;
};

} // namespace

// ---------------------------------------------------------------- min sizes

std::optional<size_t> min_size_for_format(uint16_t format) {
    switch (format) {
        case 0: return 2 + 2 + 2 + 256;
        case 2: return 2 + 2 + 2 + 2 * 256;
        case 4: return 2 + 2 + 2 + 2 + 2 + 2 + 2 + 2;
        case 6: return 2 + 2 + 2 + 2 + 2;
        case 8: return 2 + 2 + 4 + 4 + 8192 + 4;
        case 10: return 2 + 2 + 4 + 4 + 4 + 4;
        case 12: return 2 + 2 + 4 + 4 + 4;
        case 13: return 2 + 2 + 4 + 4 + 4;
        case 14: return 2 + 4 + 4;
        case 15: return 2 + 4 + 4;
        default: return std::nullopt;
    }
}

// ---------------------------------------------------------------- CmapSubtable

std::optional<CmapSubtable> CmapSubtable::read(const FontData& data) {
    const auto format = data.read_u16(0);
    if (!format) return std::nullopt;
    const auto min_size = min_size_for_format(*format);
    if (!min_size) return std::nullopt;
    if (data.len() < *min_size) return std::nullopt;
    CmapSubtable table;
    table.format_ = *format;
    table.data_ = data;
    return table;
}

uint32_t CmapSubtable::language() const {
    switch (format_) {
        case 0:
        case 2:
        case 4:
        case 6: return *data_.read_u16(4);
        case 10:
        case 12:
        case 13: return *data_.read_u32(8);
        default: return 0;
    }
}

std::optional<types::GlyphId> CmapSubtable::map_codepoint(uint32_t codepoint) const {
    switch (format_) {
        case 0: {
            const auto bytes = read_u8_array(data_, 6, 256);
            if (codepoint >= bytes.size()) return std::nullopt;
            return types::GlyphId::new_glyph(bytes[codepoint]);
        }
        case 4: {
            if (codepoint > 0xFFFF) return std::nullopt;
            const auto arrays = cmap4_arrays(data_);
            const auto segment = cmap4_find_segment(arrays, uint16_t(codepoint));
            if (!segment) return std::nullopt;
            return cmap4_lookup(arrays, uint16_t(codepoint), segment->index, segment->start_code);
        }
        case 6: {
            const uint32_t first = *data_.read_u16(6);
            if (codepoint < first) return std::nullopt;
            const size_t idx = size_t(codepoint - first);
            const uint16_t entry_count = *data_.read_u16(8);
            const size_t end = 10 + size_t(entry_count) * 2;
            const auto glyphs = detail::read_u16_array(data_, 10, end);
            if (idx >= glyphs.size()) return std::nullopt;
            return types::GlyphId::new_glyph(glyphs[idx]);
        }
        case 10: {
            const uint32_t start_char_code = *data_.read_u32(12);
            if (codepoint < start_char_code) return std::nullopt;
            const size_t idx = size_t(codepoint - start_char_code);
            const uint32_t num_chars = *data_.read_u32(16);
            const size_t end = 20 + size_t(num_chars) * 2;
            const auto glyphs = detail::read_u16_array(data_, 20, end);
            if (idx >= glyphs.size()) return std::nullopt;
            return types::GlyphId::new_glyph(glyphs[idx]);
        }
        case 12: {
            const auto groups = read_groups(data_, *data_.read_u32(12), 16);
            const auto index = cmap1213_find_group(groups, codepoint);
            if (!index) return std::nullopt;
            const auto& g = groups[*index];
            return types::GlyphId::new_glyph(g.ref_glyph_id + (codepoint - g.start_char_code));
        }
        case 13: {
            const auto groups = read_groups(data_, *data_.read_u32(12), 16);
            const auto index = cmap1213_find_group(groups, codepoint);
            if (!index) return std::nullopt;
            return types::GlyphId::new_glyph(groups[*index].ref_glyph_id);
        }
        default: return std::nullopt;
    }
}

std::vector<std::pair<uint32_t, types::GlyphId>> CmapSubtable::iter_with_limits(
    const CmapIterLimits& limits) const {
    std::vector<std::pair<uint32_t, types::GlyphId>> out;
    switch (format_) {
        case 4: {
            // Port of `Cmap4Iter`.
            const auto arrays = cmap4_arrays(data_);
            if (arrays.end_code.empty() || arrays.start_code.empty()) return out;
            uint64_t cur_begin = arrays.start_code[0];
            uint64_t cur_end = uint64_t(arrays.end_code[0]) + 1; // exclusive
            uint16_t cur_start_code = arrays.start_code[0];
            size_t ix = 0;
            while (true) {
                if (cur_begin < cur_end) {
                    const uint16_t codepoint = uint16_t(cur_begin);
                    cur_begin += 1;
                    const auto glyph = cmap4_lookup(arrays, codepoint, ix, cur_start_code);
                    if (glyph) out.emplace_back(uint32_t(codepoint), *glyph);
                    continue;
                }
                ix += 1;
                if (ix >= arrays.end_code.size() || ix >= arrays.start_code.size()) break;
                const uint64_t next_start = arrays.start_code[ix];
                const uint64_t next_end = uint64_t(arrays.end_code[ix]) + 1;
                cur_start_code = uint16_t(next_start);
                cur_begin = std::max(next_start, cur_end);
                cur_end = std::max(next_end, cur_end);
            }
            return out;
        }
        case 12:
        case 13: {
            // Port of `Cmap1213Iter`.
            const bool is_constant = format_ == 13;
            const auto groups = read_groups(data_, *data_.read_u32(12), 16);
            if (groups.empty()) return out;
            // `cmap1213_iter_group`.
            auto group_range = [&](size_t index,
                                   std::optional<uint64_t>* begin, std::optional<uint64_t>* end,
                                   uint32_t* start_code, uint32_t* ref_glyph_id) -> bool {
                if (index >= groups.size()) return false;
                const auto& g = groups[index];
                const uint64_t start = g.start_char_code;
                uint64_t stop = uint64_t(g.end_char_code) + 1;
                const uint64_t char_limit = uint64_t(limits.max_char) + 1;
                if (is_constant) {
                    stop = std::min(stop, char_limit);
                } else {
                    const uint64_t glyph_limited =
                        uint64_t(limits.glyph_count) - std::min<uint64_t>(limits.glyph_count,
                                                                         g.ref_glyph_id) +
                        uint64_t(g.start_char_code);
                    stop = std::min(stop, std::min(stop, char_limit));
                    stop = std::min(stop, glyph_limited);
                }
                *begin = start;
                *end = stop;
                *start_code = g.start_char_code;
                *ref_glyph_id = g.ref_glyph_id;
                return true;
            };
            std::optional<uint64_t> begin;
            std::optional<uint64_t> end;
            uint32_t start_code = 0;
            uint32_t ref_glyph_id = 0;
            if (!group_range(0, &begin, &end, &start_code, &ref_glyph_id)) return out;
            size_t ix = 0;
            while (true) {
                if (!begin || !end) break;
                if (*begin < *end) {
                    const uint64_t codepoint = *begin;
                    *begin += 1;
                    const uint32_t glyph = is_constant
                                               ? ref_glyph_id
                                               : ref_glyph_id + (uint32_t(codepoint) - start_code);
                    out.emplace_back(uint32_t(codepoint), types::GlyphId::new_glyph(glyph));
                    continue;
                }
                ix += 1;
                std::optional<uint64_t> next_begin;
                std::optional<uint64_t> next_end;
                uint32_t next_start_code = 0;
                uint32_t next_ref_glyph_id = 0;
                if (!group_range(ix, &next_begin, &next_end, &next_start_code, &next_ref_glyph_id)) {
                    break;
                }
                // Groups should be in order and non-overlapping.
                if (*next_begin < *end) *next_begin = *end;
                *next_end = std::max(*next_end, *end);
                begin = next_begin;
                end = next_end;
                start_code = next_start_code;
                ref_glyph_id = next_ref_glyph_id;
            }
            return out;
        }
        default: return out;
    }
}

std::vector<VariationSelectorRecord> CmapSubtable::variation_selectors() const {
    std::vector<VariationSelectorRecord> out;
    if (format_ != 14 && format_ != 15) return out;
    const uint32_t count = *data_.read_u32(6);
    const size_t end = 10 + size_t(count) * VariationSelectorRecord::RAW_BYTE_LEN;
    if (end > data_.len()) return out;
    const auto bytes = data_.bytes();
    out.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t at = 10 + size_t(i) * VariationSelectorRecord::RAW_BYTE_LEN;
        out.push_back(VariationSelectorRecord{
            detail::read_u24(bytes, at).value_or(0),
            be_u32(bytes, at + 3).value_or(0),
            be_u32(bytes, at + 7).value_or(0),
        });
    }
    return out;
}

// ---------------------------------------------------------------- UvsSubtable

std::optional<std::vector<std::pair<uint32_t, types::GlyphId>>> UvsSubtable::non_default_uvs(
    const VariationSelectorRecord& record) const {
    const size_t offset = record.non_default_uvs_offset;
    if (offset == 0) return std::nullopt;
    const auto data = data_.split_off(offset);
    if (!data) return std::nullopt;
    const auto count = data->read_u32(0);
    if (!count) return std::nullopt;
    const size_t record_len = format_ == 15 ? 6 : 5;
    // `data.slice(4..4 + count*record_len)`
    if (size_t(*count) > (SIZE_MAX - 4) / record_len) return std::nullopt;
    const size_t end = 4 + size_t(*count) * record_len;
    const auto mappings = data->slice(4, end);
    if (!mappings) return std::nullopt;
    const auto bytes = mappings->bytes();
    std::vector<std::pair<uint32_t, types::GlyphId>> out;
    out.reserve(*count);
    for (uint32_t i = 0; i < *count; ++i) {
        const size_t pos = size_t(i) * record_len;
        const auto codepoint = detail::read_u24(bytes, pos);
        if (!codepoint) return out;
        uint32_t glyph = 0;
        if (format_ == 15) {
            const auto g = detail::read_u24(bytes, pos + 3);
            if (!g) return out;
            glyph = *g;
        } else {
            const auto g = be_u16(bytes, pos + 3);
            if (!g) return out;
            glyph = *g;
        }
        out.emplace_back(*codepoint, types::GlyphId::new_glyph(glyph));
    }
    return out;
}

std::optional<MapVariant> UvsSubtable::map_variant(uint32_t codepoint, uint32_t selector) const {
    // Records are sorted by selector; binary search.
    const auto found = std::lower_bound(
        selectors_.begin(), selectors_.end(), selector,
        [](const VariationSelectorRecord& rec, uint32_t value) { return rec.var_selector < value; });
    if (found == selectors_.end() || found->var_selector != selector) return std::nullopt;
    const auto& record = *found;

    // A default UVS table short-circuits to the default mapping.
    if (record.default_uvs_offset != 0) {
        if (const auto data = data_.split_off(record.default_uvs_offset)) {
            const auto count = data->read_u32(0);
            if (count) {
                const size_t end = 4 + size_t(*count) * UnicodeRange::RAW_BYTE_LEN;
                const auto ranges = data->slice(4, end);
                if (ranges) {
                    const auto bytes = ranges->bytes();
                    // Binary search over `start..=start+additional`.
                    size_t lo = 0;
                    size_t hi = size_t(*count);
                    while (lo < hi) {
                        const size_t mid = (lo + hi) / 2;
                        const size_t at = mid * UnicodeRange::RAW_BYTE_LEN;
                        const uint32_t start = detail::read_u24(bytes, at).value_or(0);
                        const uint8_t additional = bytes.size() > at + 3 ? bytes[at + 3] : 0;
                        if (codepoint < start) {
                            hi = mid;
                        } else if (codepoint > start + uint32_t(additional)) {
                            lo = mid + 1;
                        } else {
                            return MapVariant::use_default();
                        }
                    }
                }
            }
        }
    }

    const auto mappings = non_default_uvs(record);
    if (!mappings) return std::nullopt;
    const auto it = std::lower_bound(
        mappings->begin(), mappings->end(), codepoint,
        [](const std::pair<uint32_t, types::GlyphId>& m, uint32_t value) { return m.first < value; });
    if (it == mappings->end() || it->first != codepoint) return std::nullopt;
    return MapVariant::variant(it->second);
}

std::vector<std::tuple<uint32_t, uint32_t, MapVariant>> UvsSubtable::iter_with_limits(
    const CmapIterLimits& limits) const {
    // Port of `UvsSubtableIter`.
    std::vector<std::tuple<uint32_t, uint32_t, MapVariant>> out;
    uint64_t default_uv_left = uint64_t(limits.max_char) + 1;
    uint64_t non_default_uv_left = limits.glyph_count;
    std::optional<uint32_t> cur_selector;
    size_t record_index = 0;

    // Default UVS iterator state.
    std::vector<UnicodeRange> ranges;
    size_t range_index = 0;
    uint32_t range_cur = 0;
    uint32_t range_end = 0;
    bool has_default = false;

    std::optional<std::vector<std::pair<uint32_t, types::GlyphId>>> non_default;
    size_t non_default_index = 0;

    auto load_default = [&](uint32_t offset) -> bool {
        ranges.clear();
        range_index = 0;
        range_cur = 0;
        range_end = 0;
        has_default = false;
        if (offset == 0) return false;
        const auto data = data_.split_off(offset);
        if (!data) return false;
        const auto count = data->read_u32(0);
        if (!count) return false;
        const size_t end = 4 + size_t(*count) * UnicodeRange::RAW_BYTE_LEN;
        const auto arr = data->slice(4, end);
        if (!arr) return false;
        const auto bytes = arr->bytes();
        ranges.reserve(*count);
        for (uint32_t i = 0; i < *count; ++i) {
            const size_t at = size_t(i) * UnicodeRange::RAW_BYTE_LEN;
            const auto start = detail::read_u24(bytes, at);
            if (!start) break;
            const uint8_t additional = bytes.size() > at + 3 ? bytes[at + 3] : 0;
            ranges.push_back(UnicodeRange{*start, additional});
        }
        if (ranges.empty()) return false;
        range_cur = ranges[0].start_unicode_value;
        range_end = range_cur + uint32_t(ranges[0].additional_count) + 1;
        range_index = 0;
        has_default = true;
        return true;
    };

    auto advance_selector = [&]() -> bool {
        while (record_index < selectors_.size()) {
            const auto& record = selectors_[record_index++];
            const uint32_t selector = record.var_selector;
            if (cur_selector && selector <= *cur_selector) continue;
            cur_selector = selector;
            load_default(record.default_uvs_offset);
            non_default = non_default_uvs(record);
            non_default_index = 0;
            return true;
        }
        return false;
    };

    while (true) {
        if (!cur_selector) {
            if (!advance_selector()) break;
        }
        const uint32_t selector = *cur_selector;
        bool emitted = false;
        if (has_default) {
            while (range_index < ranges.size()) {
                if (range_cur < range_end) {
                    if (default_uv_left == 0) return out;
                    default_uv_left -= 1;
                    out.emplace_back(range_cur, selector, MapVariant::use_default());
                    range_cur += 1;
                    emitted = true;
                    break;
                }
                range_index += 1;
                if (range_index >= ranges.size()) break;
                range_cur = ranges[range_index].start_unicode_value;
                range_end = range_cur + uint32_t(ranges[range_index].additional_count) + 1;
            }
            if (emitted) continue;
        }
        if (non_default && non_default_index < non_default->size()) {
            if (non_default_uv_left == 0) return out;
            non_default_uv_left -= 1;
            const auto& mapping = (*non_default)[non_default_index++];
            out.emplace_back(mapping.first, selector, MapVariant::variant(mapping.second));
            continue;
        }
        if (!advance_selector()) break;
    }
    return out;
}

// ---------------------------------------------------------------- Cmap

const std::vector<EncodingRecord>& Cmap::encoding_records() const {
    if (!records_read_) {
        records_read_ = true;
        const size_t count = size_t(num_tables());
        const size_t start = 4;
        const size_t end = start + count * EncodingRecord::RAW_BYTE_LEN;
        records_ = detail::read_array<EncodingRecord>(
            data_, start, end, EncodingRecord::RAW_BYTE_LEN,
            [](std::span<const uint8_t> bytes, size_t at) {
                return EncodingRecord{
                    PlatformId::new_(be_u16(bytes, at).value_or(0)),
                    be_u16(bytes, at + 2).value_or(0),
                    be_u32(bytes, at + 4).value_or(0),
                };
            });
    }
    return records_;
}

std::optional<CmapSubtable> Cmap::subtable(uint16_t index) const {
    const auto& records = encoding_records();
    if (index >= records.size()) return std::nullopt;
    const auto data = data_.split_off(records[index].subtable_offset);
    if (!data) return std::nullopt;
    return CmapSubtable::read(*data);
}

std::optional<types::GlyphId> Cmap::map_codepoint(uint32_t codepoint) const {
    for (const auto& record : encoding_records()) {
        const auto data = data_.split_off(record.subtable_offset);
        if (!data) continue;
        const auto table = CmapSubtable::read(*data);
        if (!table) continue;
        if (const auto gid = table->map_codepoint(codepoint)) return gid;
    }
    return std::nullopt;
}

std::optional<std::tuple<uint16_t, EncodingRecord, CmapSubtable>> Cmap::best_subtable() const {
    const auto& records = encoding_records();
    auto find = [&](PlatformId::Kind platform, uint16_t encoding_id)
        -> std::optional<std::tuple<uint16_t, EncodingRecord, CmapSubtable>> {
        for (size_t index = 0; index < records.size(); ++index) {
            const auto& record = records[index];
            if (record.platform_id.kind != platform || record.encoding_id != encoding_id) continue;
            const auto data = data_.split_off(record.subtable_offset);
            if (!data) continue;
            const auto table = CmapSubtable::read(*data);
            if (!table) continue;
            switch (table->format()) {
                case 0:
                case 4:
                case 6:
                case 10:
                case 12:
                case 13:
                    return std::make_tuple(uint16_t(index), record, *table);
                default: break;
            }
        }
        return std::nullopt;
    };
    // Symbol first, then full-repertoire, then BMP, then Mac Roman.
    if (auto r = find(PlatformId::Kind::Windows, WINDOWS_SYMBOL_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Windows, WINDOWS_UNICODE_FULL_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Unicode, UNICODE_FULL_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Unicode, UNICODE_2_0_FULL_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Windows, WINDOWS_UNICODE_BMP_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Unicode, UNICODE_2_0_BMP_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Unicode, UNICODE_ISO_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Unicode, UNICODE_1_1_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Unicode, UNICODE_1_0_ENCODING)) return r;
    if (auto r = find(PlatformId::Kind::Macintosh, 0)) return r;
    return std::nullopt;
}

std::optional<std::tuple<uint16_t, UvsSubtable>> Cmap::uvs_subtable() const {
    const auto& records = encoding_records();
    std::optional<std::tuple<uint16_t, UvsSubtable>> format14;
    // Reverse order: format 15 wins outright, format 14 keeps the last record.
    for (size_t i = records.size(); i-- > 0;) {
        const auto& record = records[i];
        if (record.platform_id.kind != PlatformId::Kind::Unicode ||
            record.encoding_id != UNICODE_VARIATION_SEQUENCES_ENCODING) {
            continue;
        }
        const auto data = data_.split_off(record.subtable_offset);
        if (!data) continue;
        const auto table = CmapSubtable::read(*data);
        if (!table) continue;
        if (table->format() == 15) {
            return std::make_tuple(uint16_t(i), UvsSubtable::from(*data, table->variation_selectors(),
                                                                 15));
        }
        if (table->format() == 14 && !format14) {
            format14 = std::make_tuple(uint16_t(i),
                                       UvsSubtable::from(*data, table->variation_selectors(), 14));
        }
    }
    return format14;
}

} // namespace read_fonts::tables::cmap
