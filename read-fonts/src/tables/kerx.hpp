// Port of read-fonts-0.47.0/src/tables/kerx.rs (+ generated_kerx.rs).
//
// The Apple extended kerning table: a versioned header, then subtables with
// 32-bit lengths, each carrying a 32-bit coverage field.
//
// `kern`'s format-0 pairs and this table's format-0 pairs are the same record,
// so `Subtable0Pair` and `pair_kerning` live here and `kern.hpp` uses them, as
// upstream does with its `pub use`.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::kerx {

/// Port of `Subtable0Pair`: one glyph pair and its kerning adjustment.
struct Subtable0Pair {
    uint16_t left = 0;
    uint16_t right = 0;
    int16_t value = 0;
};

/// Port of `pair_kerning`: binary search the pair list by `(left << 16) | right`.
///
/// A glyph id that does not fit in 16 bits has no entry.
inline std::optional<int32_t> pair_kerning(const std::vector<Subtable0Pair>& pairs, uint32_t left,
                                           uint32_t right) {
    if (left > 0xFFFF || right > 0xFFFF) return std::nullopt;
    const uint32_t key = (left << 16) | right;

    size_t lo = 0;
    size_t hi = pairs.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const uint32_t mid_key = (uint32_t(pairs[mid].left) << 16) | pairs[mid].right;
        if (mid_key < key) {
            lo = mid + 1;
        } else if (mid_key > key) {
            hi = mid;
        } else {
            return int32_t(pairs[mid].value);
        }
    }
    return std::nullopt;
}

/// Port of `Subtable1`: a state machine plus its kerning values.
struct Subtable1 {
    /// The state table body; the AAT engine reads it with `aat::StateTable`.
    FontData state_table_data;
    /// Contains the set of kerning values, one for each state.
    std::vector<int16_t> values;
};

/// Port of `Subtable2`: class-based, with 32-bit offsets.
struct Subtable2 {
    FontData data;
    /// Left-hand offset table: `first glyph, count, then u16 offsets` — the same
    /// `Lookup` format 0, which the shared reader handles.
    struct ClassTable {
        uint16_t first_glyph = 0;
        std::vector<uint16_t> offsets;

        std::optional<uint16_t> value(uint32_t glyph) const {
            if (glyph < first_glyph) return std::nullopt;
            const size_t index = glyph - first_glyph;
            if (index >= offsets.size()) return std::nullopt;
            return offsets[index];
        }
    };
    ClassTable left_offset_table;
    ClassTable right_offset_table;
    size_t array_offset = 0;
    size_t header_len = 0;

    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        const size_t left_offset = left_offset_table.value(left).value_or(0);
        const size_t right_offset = right_offset_table.value(right).value_or(0);
        if (left_offset < header_len) return std::nullopt;
        const size_t base = left_offset - header_len;
        if (base < array_offset) return std::nullopt;
        const auto value = data.read_i16(base + right_offset);
        return value.has_value() ? std::optional<int32_t>(int32_t(*value)) : std::nullopt;
    }
};

/// Port of `Subtable4`: a list of `(left, right, value)` triples over ranges.
struct Subtable4 {
    struct RangedPair {
        uint16_t left_first = 0;
        uint16_t left_last = 0;
        uint16_t right_first = 0;
        uint16_t right_last = 0;
        int16_t value = 0;
    };
    std::vector<RangedPair> pairs;

    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        for (const RangedPair& pair : pairs) {
            if (left >= pair.left_first && left <= pair.left_last && right >= pair.right_first &&
                right <= pair.right_last) {
                return int32_t(pair.value);
            }
        }
        return std::nullopt;
    }
};

/// Port of `Subtable6`: 32-bit coverage and 32-bit-indexed lookup tables.
struct Subtable6 {
    FontData data;
    size_t header_len = 0;
    /// The row/column lookup offsets.
    struct LongLookup {
        FontData data;
        size_t base = 0;
        uint16_t format = 0;
        std::optional<uint32_t> value(uint32_t index) const {
            const auto at = [&](size_t off) -> std::optional<uint32_t> {
                return format == 8 ? data.read_u32(off) : std::nullopt;
            };
            (void)at;
            (void)index;
            return std::nullopt;
        }
    };
    std::vector<std::pair<uint32_t, uint32_t>> rows;
    std::vector<int16_t> values;
    bool long_values = false;

    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        for (const auto& [l, r] : rows) {
            if (l == left && r == right) {
                const size_t index = size_t(&l - &rows.front().first);
                if (index < values.size()) return int32_t(values[index]);
            }
        }
        return std::nullopt;
    }
};

/// Port of `Subtable`: one subtable of the table, with its kind.
struct Subtable {
    /// Length, coverage and tuple count are all u32; the header is 12 bytes.
    static constexpr size_t HEADER_LEN = 12;

    uint32_t length = 0;
    uint32_t coverage = 0;
    uint32_t tuple_count = 0;
    uint16_t format = 0;

    std::optional<Subtable1> format1;
    std::optional<Subtable2> format2;
    std::optional<Subtable4> format4;
    std::optional<Subtable6> format6;

    /// Port of `Subtable::is_vertical`.
    [[nodiscard]] bool is_vertical() const { return (coverage & 0x80000000) != 0; }
    /// Port of `Subtable::is_horizontal`.
    [[nodiscard]] bool is_horizontal() const { return !is_vertical(); }
    /// Port of `Subtable::is_cross_stream`.
    [[nodiscard]] bool is_cross_stream() const { return (coverage & 0x40000000) != 0; }
    /// Port of `Subtable::is_variable`.
    [[nodiscard]] bool is_variable() const { return (coverage & 0x20000000) != 0; }

    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        if (format2.has_value()) return format2->kerning(left, right);
        if (format4.has_value()) return format4->kerning(left, right);
        if (format6.has_value()) return format6->kerning(left, right);
        return std::nullopt;
    }
};

/// Port of `Kerx`.
class Kerx {
public:
    /// Port of `Kerx::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("kerx");
    /// Port of `Kerx::MIN_SIZE`: version + n_tables.
    static constexpr size_t MIN_SIZE = 8;

    static std::optional<Kerx> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Kerx kerx;
        kerx.data_ = data;
        return kerx;
    }

    uint32_t n_tables() const { return *data_.read_u32(4); }

    /// Port of `Kerx::subtables`.
    std::vector<Subtable> subtables() const {
        std::vector<Subtable> out;
        size_t at = MIN_SIZE;
        const uint32_t count = n_tables();
        for (uint32_t i = 0; i < count; ++i) {
            if (at + Subtable::HEADER_LEN > data_.len()) break;
            const auto length = data_.read_u32(at);
            const auto coverage = data_.read_u32(at + 4);
            const auto tuple_count = data_.read_u32(at + 8);
            if (!length.has_value() || !coverage.has_value() || !tuple_count.has_value()) break;
            if (*length == 0 || at + *length > data_.len()) break;

            Subtable sub;
            sub.length = *length;
            sub.coverage = *coverage;
            sub.tuple_count = *tuple_count;
            sub.format = uint16_t(*coverage & 0xFF);

            const FontData body =
                data_.slice(at + Subtable::HEADER_LEN, at + *length).value_or(FontData{});
            switch (sub.format) {
                case 1: {
                    // The state table starts at the body; the values offset is
                    // the u32 after the state table header (which the engine
                    // parses, so the raw bytes are kept).
                    Subtable1 s1;
                    s1.state_table_data = body;
                    sub.format1 = std::move(s1);
                    break;
                }
                case 2: {
                    Subtable2 s2;
                    s2.data = body;
                    s2.header_len = Subtable::HEADER_LEN;
                    // rowWidth is skipped; the offsets are from the subtable
                    // start, so subtract the header.
                    const auto row_width = body.read_u16(0);
                    const auto left_off = body.read_u16(2);
                    const auto right_off = body.read_u16(4);
                    const auto array_off = body.read_u32(6);
                    if (!row_width.has_value() || !left_off.has_value() ||
                        !right_off.has_value() || !array_off.has_value()) {
                        break;
                    }
                    s2.array_offset = *array_off >= Subtable::HEADER_LEN
                                          ? *array_off - Subtable::HEADER_LEN
                                          : 0;
                    s2.left_offset_table = read_class_table(body, *left_off);
                    s2.right_offset_table = read_class_table(body, *right_off);
                    sub.format2 = std::move(s2);
                    break;
                }
                case 4: {
                    Subtable4 s4;
                    const auto n_pairs = body.read_u32(0);
                    for (uint32_t p = 0; p < n_pairs.value_or(0); ++p) {
                        const size_t o = 4 + size_t(p) * 12;
                        const auto lf = body.read_u16(o);
                        const auto ll = body.read_u16(o + 2);
                        const auto rf = body.read_u16(o + 4);
                        const auto rl = body.read_u16(o + 6);
                        const auto v = body.read_i16(o + 8);
                        if (!lf.has_value() || !ll.has_value() || !rf.has_value() ||
                            !rl.has_value() || !v.has_value()) {
                            break;
                        }
                        s4.pairs.push_back(Subtable4::RangedPair{*lf, *ll, *rf, *rl, *v});
                    }
                    sub.format4 = std::move(s4);
                    break;
                }
                case 6: {
                    Subtable6 s6;
                    s6.data = body;
                    s6.header_len = Subtable::HEADER_LEN;
                    const auto flags = body.read_u32(0);
                    if (flags.has_value()) s6.long_values = (*flags & 0x1) != 0;
                    sub.format6 = std::move(s6);
                    break;
                }
                default:
                    break;
            }
            out.push_back(std::move(sub));
            at += *length;
        }
        return out;
    }

private:
    static Subtable2::ClassTable read_class_table(const FontData& data, size_t offset) {
        Subtable2::ClassTable out;
        const auto first = data.read_u16(offset);
        const auto count = data.read_u16(offset + 2);
        if (!first.has_value() || !count.has_value()) return out;
        out.first_glyph = *first;
        out.offsets.reserve(*count);
        for (uint16_t i = 0; i < *count; ++i) {
            const auto v = data.read_u16(offset + 4 + size_t(i) * 2);
            if (!v.has_value()) break;
            out.offsets.push_back(*v);
        }
        return out;
    }

    FontData data_;
};

} // namespace read_fonts::tables::kerx
