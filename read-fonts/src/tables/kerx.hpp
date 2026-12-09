// Port of read-fonts-0.47.0/src/tables/kerx.rs (+ generated_kerx.rs).
//
// The Apple extended kerning table: a versioned header, then subtables that
// carry their own length, a 32-bit coverage word and a tuple count.
//
// Layout rule that catches every implementation: **`Subtable::full_data` is the
// whole subtable including its 12-byte header, while every offset inside format
// 2, 4 and 6 is relative to the subtable start.** Upstream's `Subtable::data()`
// is the *body*, and each reader subtracts `HEADER_LEN` from its offsets before
// slicing the body. The port stores `body` in the format records and subtracts
// the header at the same points.
//
// `kern`'s format-0 pairs are the same record, so `Subtable0Pair` and
// `pair_kerning` live here and `kern.hpp` uses them, as upstream's `pub use`
// does.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "tables/aat.hpp"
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

/// Port of `Subtable0`: a sorted list of glyph pairs.
struct Subtable0 {
    /// Port of `Subtable0::offset_data`: the whole subtable (header included),
    /// because a tuple value offset is relative to the subtable start.
    FontData full_data;
    std::vector<Subtable0Pair> pairs;

    /// Port of `Subtable0::kerning`.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        return pair_kerning(pairs, left, right);
    }
};

/// Port of `Subtable1`: a state machine plus its kerning values.
struct Subtable1 {
    /// Port of `Subtable1::state_table`: the extended machine at the body start.
    aat::ExtendedStateTable state_table;
    /// Port of `Subtable1::values`: i16 values from the values offset to the end
    /// of the subtable.
    std::vector<int16_t> values;
};

/// Port of `Subtable2`: class-based kerning with 32-bit offsets.
struct Subtable2 {
    /// Port of `Subtable2::data`: the subtable body.
    FontData data;
    /// Port of `Subtable2::left_offset_table` / `right_offset_table`.
    aat::Lookup left_offset_table;
    aat::Lookup right_offset_table;
    /// Port of `Subtable2::array`: i16 values from the array offset to the end.
    std::vector<int16_t> array;

    /// Port of `Subtable2::kerning`.
    ///
    /// The class values are byte offsets into the kerning array: the left values
    /// are pre-multiplied by the row width and the right values by the size of
    /// one value (two bytes), so the sum halves into an array index.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        if (left > 0xFFFF || right > 0xFFFF) return std::nullopt;
        const uint32_t left_offset = left_offset_table.value_u16(uint16_t(left)).value_or(0);
        const uint32_t right_offset = right_offset_table.value_u16(uint16_t(right)).value_or(0);
        const size_t idx = (size_t(left_offset) + size_t(right_offset)) / 2;
        if (idx >= array.size()) return std::nullopt;
        return int32_t(array[idx]);
    }
};

/// Port of `Subtable4Actions`: what a type-4 action index points into.
struct Subtable4Actions {
    enum class Kind { ControlPoints, AnchorPoints, ControlPointCoords };
    Kind kind = Kind::ControlPoints;
    /// Control points / anchor indices are `u16`; coordinates are `i16`.
    std::vector<uint16_t> points;
    std::vector<int16_t> coords;
};

/// Port of `Subtable4`: a state machine doing cursive/mark attachment.
struct Subtable4 {
    aat::ExtendedStateTable state_table;
    uint32_t flags = 0;
    Subtable4Actions actions;
};

/// Port of `Subtable6`: a row/column lookup pair indexing a kerning matrix.
struct Subtable6 {
    /// Port of `Subtable6::ShortValues` / `LongValues`.
    bool long_values = false;
    /// The subtable body; only the tuple path would need it, and format 6
    /// resolves tuples through its own vector, so it is kept for the shared
    /// pair-helper signature.
    FontData data;
    aat::Lookup rows;
    aat::Lookup columns;
    /// The matrix, `i16` for short values and `i32` for long ones.
    std::vector<int16_t> short_array;
    std::vector<int32_t> long_array;
    /// Port of the optional `kerning_vector`: when present, the matrix holds
    /// offsets into it (in half-units) rather than values.
    std::optional<std::vector<int16_t>> kerning_vector;

    /// Port of `Subtable6::kerning`.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        if (left > 0xFFFF || right > 0xFFFF) return std::nullopt;
        const auto tuple_kern = [&](int32_t value) -> std::optional<int32_t> {
            if (!kerning_vector.has_value()) return value;
            const size_t ix = size_t(value) >> 1;
            if (ix >= kerning_vector->size()) return std::nullopt;
            return int32_t((*kerning_vector)[ix]);
        };
        if (long_values) {
            const size_t left_idx = rows.value_u32(uint16_t(left)).value_or(0);
            const size_t right_idx = columns.value_u32(uint16_t(right)).value_or(0);
            const size_t idx = left_idx + right_idx;
            if (idx >= long_array.size()) return std::nullopt;
            return tuple_kern(long_array[idx]);
        }
        const size_t left_idx = rows.value_u16(uint16_t(left)).value_or(0);
        const size_t right_idx = columns.value_u16(uint16_t(right)).value_or(0);
        const size_t idx = left_idx + right_idx;
        if (idx >= short_array.size()) return std::nullopt;
        return tuple_kern(int32_t(short_array[idx]));
    }
};

/// Port of `SubtableKind`: one parsed subtable body.
struct SubtableKind {
    std::optional<Subtable0> format0;
    std::optional<Subtable1> format1;
    std::optional<Subtable2> format2;
    std::optional<Subtable4> format4;
    std::optional<Subtable6> format6;

    [[nodiscard]] bool is_format0() const { return format0.has_value(); }
    [[nodiscard]] bool is_format1() const { return format1.has_value(); }
    [[nodiscard]] bool is_format2() const { return format2.has_value(); }
    [[nodiscard]] bool is_format4() const { return format4.has_value(); }
    [[nodiscard]] bool is_format6() const { return format6.has_value(); }

    /// Port of the shared `simple_kerning` on the three pair formats.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        if (format0.has_value()) return format0->kerning(left, right);
        if (format2.has_value()) return format2->kerning(left, right);
        if (format6.has_value()) return format6->kerning(left, right);
        return std::nullopt;
    }
};

/// Port of `Subtable`: one subtable of the table, with its parsed kind.
struct Subtable {
    /// Port of `Subtable::HEADER_LEN`: length, coverage, tuple count, all u32.
    static constexpr size_t HEADER_LEN = 12;

    uint32_t length = 0;
    uint32_t coverage = 0;
    uint32_t tuple_count = 0;
    /// Port of `Subtable::full_data`: the whole subtable, header included.
    FontData full_data;
    /// Port of `Subtable::data()`: the body after the header.
    FontData body;
    /// Port of `Subtable::kind()`: `nullopt` if the body is unreadable.
    std::optional<SubtableKind> kind;

    /// Port of `Subtable::is_vertical`.
    [[nodiscard]] bool is_vertical() const { return (coverage & 0x80000000u) != 0; }
    /// Port of `Subtable::is_horizontal`.
    [[nodiscard]] bool is_horizontal() const { return !is_vertical(); }
    /// Port of `Subtable::is_cross_stream`.
    [[nodiscard]] bool is_cross_stream() const { return (coverage & 0x40000000u) != 0; }
    /// Port of `Subtable::is_variable`.
    [[nodiscard]] bool is_variable() const { return (coverage & 0x20000000u) != 0; }
    /// Port of `Subtable::process_direction`: true means right-to-left.
    [[nodiscard]] bool process_direction() const { return (coverage & 0x10000000u) != 0; }
    /// Port of `Subtable::data()`.
    [[nodiscard]] const FontData& data() const { return body; }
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

    uint32_t n_tables() const { return data_.read_u32(4).value_or(0); }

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
            // `read_len_at` returns the length field as-is, so it includes the
            // header; a subtable that claims less than its own header is broken.
            if (*length < Subtable::HEADER_LEN || at + *length > data_.len()) break;

            Subtable sub;
            sub.length = *length;
            sub.coverage = *coverage;
            sub.tuple_count = *tuple_count;
            sub.full_data = data_.slice(at, at + *length).value_or(FontData{});
            sub.body = data_.slice(at + Subtable::HEADER_LEN, at + *length).value_or(FontData{});
            sub.kind = read_kind(sub.body, sub.coverage, sub.tuple_count);

            out.push_back(std::move(sub));
            at += *length;
        }
        return out;
    }

private:
    /// Port of `SubtableKind::read_with_args`: the format is the low byte of
    /// `coverage`, and formats 3 and 5 do not exist.
    static std::optional<SubtableKind> read_kind(const FontData& body, uint32_t coverage,
                                                 uint32_t tuple_count) {
        const uint16_t format = uint16_t(coverage & 0xFF);
        switch (format) {
            case 0: {
                SubtableKind kind;
                const auto n_pairs = body.read_u32(0);
                if (!n_pairs.has_value()) return std::nullopt;
                Subtable0 s0;
                s0.full_data = body;  // replaced by the caller with the full slice
                s0.pairs.reserve(*n_pairs);
                for (uint32_t p = 0; p < *n_pairs; ++p) {
                    const size_t o = 16 + size_t(p) * 6;
                    const auto left = body.read_u16(o);
                    const auto right = body.read_u16(o + 2);
                    const auto value = body.read_i16(o + 4);
                    if (!left.has_value() || !right.has_value() || !value.has_value()) {
                        return std::nullopt;
                    }
                    s0.pairs.push_back(Subtable0Pair{*left, *right, *value});
                }
                kind.format0 = std::move(s0);
                return kind;
            }
            case 1: {
                const auto machine = aat::ExtendedStateTable::read(body);
                if (!machine.has_value()) return std::nullopt;
                // The values offset is the u32 right after the 16-byte state
                // header, relative to the body.
                const auto values_offset = body.read_u32(aat::ExtendedStateTable::HEADER_LEN);
                if (!values_offset.has_value()) return std::nullopt;
                if (body.len() < *values_offset) return std::nullopt;
                Subtable1 s1;
                s1.state_table = *machine;
                // `safe_read_array_to_end`: as many i16 as fit.
                const size_t n = (body.len() - *values_offset) / 2;
                s1.values.reserve(n);
                for (size_t i = 0; i < n; ++i) {
                    s1.values.push_back(*body.read_i16(*values_offset + i * 2));
                }
                SubtableKind kind;
                kind.format1 = std::move(s1);
                return kind;
            }
            case 2: {
                // `rowWidth` is skipped as a u32, so the three offsets are at
                // bytes 4, 8 and 12 of the body. All three are relative to the
                // subtable start, so the header length comes off first.
                const auto left_raw = body.read_u32(4);
                const auto right_raw = body.read_u32(8);
                const auto array_raw = body.read_u32(12);
                if (!left_raw.has_value() || !right_raw.has_value() || !array_raw.has_value()) {
                    return std::nullopt;
                }
                const auto rel = [](uint32_t v) -> std::optional<size_t> {
                    if (v < Subtable::HEADER_LEN) return std::nullopt;
                    return size_t(v - Subtable::HEADER_LEN);
                };
                const auto left_off = rel(*left_raw);
                const auto right_off = rel(*right_raw);
                const auto array_off = rel(*array_raw);
                if (!left_off.has_value() || !right_off.has_value() || !array_off.has_value()) {
                    return std::nullopt;
                }
                const auto left_table = aat::Lookup::read(body, *left_off);
                const auto right_table = aat::Lookup::read(body, *right_off);
                if (!left_table.has_value() || !right_table.has_value()) return std::nullopt;
                if (body.len() < *array_off) return std::nullopt;

                Subtable2 s2;
                s2.data = body;
                s2.left_offset_table = *left_table;
                s2.right_offset_table = *right_table;
                const size_t n = (body.len() - *array_off) / 2;
                s2.array.reserve(n);
                for (size_t i = 0; i < n; ++i) {
                    s2.array.push_back(*body.read_i16(*array_off + i * 2));
                }
                SubtableKind kind;
                kind.format2 = std::move(s2);
                return kind;
            }
            case 4: {
                const auto machine = aat::ExtendedStateTable::read(body);
                if (!machine.has_value()) return std::nullopt;
                const auto flags = body.read_u32(aat::ExtendedStateTable::HEADER_LEN);
                if (!flags.has_value()) return std::nullopt;
                const uint32_t action_type = (*flags & 0xC0000000u) >> 30;
                const size_t offset = size_t(*flags & 0x00FFFFFFu);
                if (body.len() < offset) return std::nullopt;

                Subtable4 s4;
                s4.state_table = *machine;
                s4.flags = *flags;
                switch (action_type) {
                    case 0: {
                        s4.actions.kind = Subtable4Actions::Kind::ControlPoints;
                        const size_t n = (body.len() - offset) / 2;
                        s4.actions.points.reserve(n);
                        for (size_t i = 0; i < n; ++i) {
                            s4.actions.points.push_back(*body.read_u16(offset + i * 2));
                        }
                        break;
                    }
                    case 1: {
                        s4.actions.kind = Subtable4Actions::Kind::AnchorPoints;
                        const size_t n = (body.len() - offset) / 2;
                        s4.actions.points.reserve(n);
                        for (size_t i = 0; i < n; ++i) {
                            s4.actions.points.push_back(*body.read_u16(offset + i * 2));
                        }
                        break;
                    }
                    case 2: {
                        s4.actions.kind = Subtable4Actions::Kind::ControlPointCoords;
                        const size_t n = (body.len() - offset) / 2;
                        s4.actions.coords.reserve(n);
                        for (size_t i = 0; i < n; ++i) {
                            s4.actions.coords.push_back(*body.read_i16(offset + i * 2));
                        }
                        break;
                    }
                    default:
                        // Upstream reports `MalformedData` for an action type of
                        // 3, which drops the whole subtable.
                        return std::nullopt;
                }
                SubtableKind kind;
                kind.format4 = std::move(s4);
                return kind;
            }
            case 6: {
                // flags, rowCount, columnCount, then three (or four) offsets
                // relative to the subtable start.
                const auto flags = body.read_u32(0);
                if (!flags.has_value()) return std::nullopt;
                const auto row_count = body.read_u16(4);
                const auto column_count = body.read_u16(6);
                const auto row_raw = body.read_u32(8);
                const auto column_raw = body.read_u32(12);
                const auto array_raw = body.read_u32(16);
                if (!row_count.has_value() || !column_count.has_value() ||
                    !row_raw.has_value() || !column_raw.has_value() || !array_raw.has_value()) {
                    return std::nullopt;
                }
                const auto rel = [](uint32_t v) -> std::optional<size_t> {
                    if (v < Subtable::HEADER_LEN) return std::nullopt;
                    return size_t(v - Subtable::HEADER_LEN);
                };
                const auto row_off = rel(*row_raw);
                const auto column_off = rel(*column_raw);
                const auto array_off = rel(*array_raw);
                if (!row_off.has_value() || !column_off.has_value() || !array_off.has_value()) {
                    return std::nullopt;
                }

                std::optional<std::vector<int16_t>> vector;
                if (tuple_count != 0) {
                    const auto vector_raw = body.read_u32(20);
                    if (!vector_raw.has_value()) return std::nullopt;
                    const auto vector_off = rel(*vector_raw);
                    if (!vector_off.has_value() || body.len() < *vector_off) return std::nullopt;
                    std::vector<int16_t> values;
                    const size_t n = (body.len() - *vector_off) / 2;
                    values.reserve(n);
                    for (size_t i = 0; i < n; ++i) {
                        values.push_back(*body.read_i16(*vector_off + i * 2));
                    }
                    vector = std::move(values);
                }

                const auto rows = aat::Lookup::read(body, *row_off);
                const auto columns = aat::Lookup::read(body, *column_off);
                if (!rows.has_value() || !columns.has_value()) return std::nullopt;
                if (body.len() < *array_off) return std::nullopt;

                Subtable6 s6;
                s6.data = body;
                s6.long_values = (*flags & 1) != 0;
                s6.rows = *rows;
                s6.columns = *columns;
                s6.kerning_vector = std::move(vector);
                if (s6.long_values) {
                    const size_t n = (body.len() - *array_off) / 4;
                    s6.long_array.reserve(n);
                    for (size_t i = 0; i < n; ++i) {
                        s6.long_array.push_back(*body.read_i32(*array_off + i * 4));
                    }
                } else {
                    const size_t n = (body.len() - *array_off) / 2;
                    s6.short_array.reserve(n);
                    for (size_t i = 0; i < n; ++i) {
                        s6.short_array.push_back(*body.read_i16(*array_off + i * 2));
                    }
                }
                SubtableKind kind;
                kind.format6 = std::move(s6);
                return kind;
            }
            default:
                return std::nullopt;
        }
    }

    FontData data_;
};

} // namespace read_fonts::tables::kerx
