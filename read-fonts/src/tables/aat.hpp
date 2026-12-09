// Port of read-fonts-0.47.0/src/tables/aat.rs, the parts every AAT table shares:
// the `Lookup` value tables and the state tables.
//
// `Lookup` maps a glyph id to a value in six formats (0, 2, 4, 6, 8, 10). The
// state machines in `morx`, `kerx` and `kern` all run over `StateTable` /
// `ExtendedStateTable`; their differences (legacy byte fields vs extended
// `Lookup` offsets) are the two `StateTableParts` shapes below.

#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::aat {

/// Port of `LookupValue`: the value type a `Lookup` yields. The port only needs
/// the two the AAT tables use.
enum class LookupValueKind { U16, U32 };

[[nodiscard]] constexpr size_t lookup_value_size(LookupValueKind kind) {
    return kind == LookupValueKind::U16 ? 2 : 4;
}

/// Port of `Lookup`: a glyph-indexed value table.
///
/// The port reads the value at an index rather than exposing the parsed subtables,
/// because every caller only ever asks for one glyph's value.
class Lookup {
public:
    /// Port of `Lookup::read`.
    static std::optional<Lookup> read(const FontData& data, size_t offset) {
        const auto format = data.read_u16(offset);
        if (!format.has_value()) return std::nullopt;
        Lookup lookup;
        lookup.data_ = data;
        lookup.base_ = offset;
        lookup.format_ = *format;
        return lookup;
    }

    [[nodiscard]] uint16_t format() const { return format_; }

    /// Port of `Lookup::value`, for a 16-bit value.
    std::optional<uint16_t> value_u16(uint16_t index) const {
        const auto v = read_value(index, LookupValueKind::U16);
        return v.has_value() ? std::optional<uint16_t>(uint16_t(*v)) : std::nullopt;
    }

    /// Port of `Lookup::value`, for a 32-bit value.
    std::optional<uint32_t> value_u32(uint16_t index) const {
        return read_value(index, LookupValueKind::U32);
    }

private:
    /// The shared body of `Lookup::{0,2,4,6,8,10}::value`.
    std::optional<uint32_t> read_value(uint16_t index, LookupValueKind kind) const {
        const size_t size = lookup_value_size(kind);
        const auto read_at = [&](size_t at) -> std::optional<uint32_t> {
            return kind == LookupValueKind::U16 ? std::optional<uint32_t>(data_.read_u16(at).value_or(0))
                                                : data_.read_u32(at);
        };

        switch (format_) {
            case 0: {
                // An array indexed by glyph id.
                return read_at(base_ + 2 + size_t(index) * size);
            }
            case 2: {
                // Segments of (last, first, value); binary search on `first`.
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return std::nullopt;
                size_t lo = 0;
                size_t hi = *n_units;
                size_t found = 0;
                bool exact = false;
                while (lo < hi) {
                    const size_t mid = lo + (hi - lo) / 2;
                    const auto first = segment_first(base_, mid);
                    if (!first.has_value()) return std::nullopt;
                    if (*first < index) {
                        lo = mid + 1;
                    } else if (*first > index) {
                        hi = mid;
                    } else {
                        found = mid;
                        exact = true;
                        break;
                    }
                }
                if (!exact) {
                    if (lo == 0) return std::nullopt;
                    found = lo - 1;
                }
                const auto last = segment_last(base_, found);
                const auto first = segment_first(base_, found);
                if (!last.has_value() || !first.has_value()) return std::nullopt;
                if (index < *first || index > *last) return std::nullopt;
                return read_at(base_ + 6 + found * 6 + 4);
            }
            case 4: {
                // Segments of (last, first, value_offset); the value is an array
                // at that offset, indexed from the segment's first glyph.
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return std::nullopt;
                size_t lo = 0;
                size_t hi = *n_units;
                size_t found = 0;
                bool exact = false;
                while (lo < hi) {
                    const size_t mid = lo + (hi - lo) / 2;
                    const auto first = segment_first(base_, mid);
                    if (!first.has_value()) return std::nullopt;
                    if (*first < index) {
                        lo = mid + 1;
                    } else if (*first > index) {
                        hi = mid;
                    } else {
                        found = mid;
                        exact = true;
                        break;
                    }
                }
                if (!exact) {
                    if (lo == 0) return std::nullopt;
                    found = lo - 1;
                }
                const auto last = segment_last(base_, found);
                const auto first = segment_first(base_, found);
                const auto offset = data_.read_u16(base_ + 6 + found * 6 + 4);
                if (!last.has_value() || !first.has_value() || !offset.has_value()) {
                    return std::nullopt;
                }
                if (index < *first || index > *last) return std::nullopt;
                return read_at(base_ + *offset + size_t(index - *first) * size);
            }
            case 6: {
                // Sorted (glyph, value) records.
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return std::nullopt;
                const size_t entry = 2 + size;
                size_t lo = 0;
                size_t hi = *n_units;
                while (lo < hi) {
                    const size_t mid = lo + (hi - lo) / 2;
                    const auto glyph = data_.read_u16(base_ + 6 + mid * entry);
                    if (!glyph.has_value()) return std::nullopt;
                    if (*glyph < index) {
                        lo = mid + 1;
                    } else if (*glyph > index) {
                        hi = mid;
                    } else {
                        return read_at(base_ + 6 + mid * entry + 2);
                    }
                }
                return std::nullopt;
            }
            case 8: {
                // A contiguous run: first glyph, count, then the values.
                const auto count = data_.read_u16(base_ + 4);
                if (!count.has_value() || index >= *count) return std::nullopt;
                return read_at(base_ + 6 + size_t(index) * size);
            }
            case 10: {
                // A run: first glyph, count, then the values.
                const auto first = data_.read_u16(base_ + 2);
                const auto count = data_.read_u16(base_ + 4);
                if (!first.has_value() || !count.has_value()) return std::nullopt;
                if (index < *first || index >= uint16_t(*first + *count)) return std::nullopt;
                return read_at(base_ + 6 + size_t(index - *first) * size);
            }
            default:
                return std::nullopt;
        }
    }

    /// `LookupSegment2::first_glyph` for format 2, `LookupSegment4::first_glyph`
    /// for format 4 — both are the second u16 of the 6-byte record.
    std::optional<uint16_t> segment_first(size_t base, size_t i) const {
        return data_.read_u16(base + 6 + i * 6);
    }
    std::optional<uint16_t> segment_last(size_t base, size_t i) const {
        return data_.read_u16(base + 6 + i * 6);
    }

    FontData data_;
    size_t base_ = 0;
    uint16_t format_ = 0;
};

/// Port of `StateEntry`: one row of a state table.
struct StateEntry {
    uint16_t new_state = 0;
    uint16_t flags = 0;
    /// The entry's payload (the index into a per-class table, or a value).
    std::vector<uint16_t> value;
};

} // namespace read_fonts::tables::aat
