// Port of harfrust-0.16.1/src/ot/lookup/coverage.rs
//
// Coverage and class-definition tables, reduced to the arrays they search.
//
// Rust stores `BigEndian<GlyphId16>` slices and byte-swaps on access. The port
// keeps the raw bytes and decodes on lookup instead: the records are 2- or
// 3-byte big-endian integers, so a view is (span, count, width) and `get`
// reads in place. That avoids both a copy and a second representation.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "ot/lookup/uints.hpp"
#include "types.hpp"

namespace harfrust::ot {

/// Port of `RangeRecord`: a glyph range and the coverage index of its first
/// glyph, 2-byte glyph IDs.
struct RangeRecord {
    uint16_t start_glyph_id = 0;
    uint16_t end_glyph_id = 0;
    uint16_t start_coverage_index = 0;
};

/// Port of `RangeRecord2`: the same with 24-bit glyph IDs.
struct RangeRecord2 {
    uint32_t start_glyph_id = 0;
    uint32_t end_glyph_id = 0;
    uint32_t start_coverage_index = 0;
};

/// Port of `ClassRangeRecord`.
struct ClassRangeRecord {
    uint16_t start_glyph_id = 0;
    uint16_t end_glyph_id = 0;
    uint16_t klass = 0;
};

/// Port of `ClassRangeRecord2`.
struct ClassRangeRecord2 {
    uint32_t start_glyph_id = 0;
    uint32_t end_glyph_id = 0;
    uint16_t klass = 0;
};

namespace detail {

/// The position of `gid` among sorted ranges, port of `find_range`.
///
/// Rust uses `binary_search_by` with a comparator that returns Equal when the
/// glyph falls inside a range. The same three-way logic is written out because
/// `std::lower_bound` cannot express "inside".
template <typename T, typename G, typename Bounds>
const T* find_range(std::span<const T> ranges, G gid, Bounds bounds) {
    size_t lo = 0;
    size_t hi = ranges.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const auto [start, end] = bounds(ranges[mid]);
        if (end < gid) {
            lo = mid + 1;
        } else if (start > gid) {
            hi = mid;
        } else {
            return &ranges[mid];
        }
    }
    return nullptr;
}

/// Decode `count` records of the given layout from `bytes`; `nullopt` when the
/// bytes are too short. Each record's fields come from `decode`.
template <typename T, typename Decode>
std::optional<std::vector<T>> decode_records(std::span<const uint8_t> bytes, size_t offset,
                                             size_t count, size_t record_size, Decode decode) {
    if (record_size != 0 && count > SIZE_MAX / record_size) return std::nullopt;
    const size_t needed = count * record_size;
    if (offset > bytes.size() || needed > bytes.size() - offset) return std::nullopt;
    std::vector<T> out;
    out.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        out.push_back(decode(bytes.subspan(offset + i * record_size, record_size)));
    }
    return out;
}

} // namespace detail

/// A coverage table: the glyphs it covers, each with a coverage index.
///
/// Port of `Coverage`. The four OpenType formats reduce to two shapes: a sorted
/// list of glyphs, or sorted ranges. The 24-bit variants differ only in the
/// width of the glyph IDs.
struct Coverage {
    enum class Kind { None, Glyphs, Ranges, Glyphs24, Ranges24 };

    Kind kind = Kind::None;

    /// Format 1: sorted glyphs, each covered at its position.
    std::vector<uint16_t> glyphs;
    /// Format 2: sorted ranges.
    std::vector<RangeRecord> ranges;
    /// Format 3: sorted 24-bit glyphs.
    std::vector<uint32_t> glyphs24;
    /// Format 4: sorted 24-bit ranges.
    std::vector<RangeRecord2> ranges24;

    /// Port of `Coverage::default()` (the `None` variant).
    Coverage() = default;

    /// Port of `Coverage::new`: reads whichever format the table declares.
    static Coverage new_(std::span<const uint8_t> data);

    /// Port of `Coverage::required`: present and readable.
    static std::optional<Coverage> required(std::span<const uint8_t> data) {
        Coverage c = new_(data);
        if (c.is_none()) return std::nullopt;
        return c;
    }

    [[nodiscard]] bool is_none() const { return kind == Kind::None; }

    /// Port of `Coverage::present`.
    [[nodiscard]] const Coverage* present() const { return is_none() ? nullptr : this; }

    /// Port of `Coverage::get`: the coverage index of `gid`, if covered.
    [[nodiscard]] std::optional<uint32_t> get(uint32_t gid) const;

    /// Port of `Coverage::covers`.
    [[nodiscard]] bool covers(uint32_t gid) const { return get(gid).has_value(); }

    /// Port of `Coverage::cost`: bits in the length of the array searched.
    [[nodiscard]] uint32_t cost() const;
};

/// A class definition table: the class of each glyph, 0 if unlisted.
struct ClassDef {
    enum class Kind { None, Array, Ranges, Array24, Ranges24 };

    Kind kind = Kind::None;

    /// Format 1: the classes of consecutive glyphs from `start`.
    uint16_t start = 0;
    std::vector<uint16_t> classes;
    /// Format 2: sorted glyph ranges, each with a class.
    std::vector<ClassRangeRecord> ranges;
    /// Format 3: the 24-bit classes of consecutive glyphs from a 24-bit start.
    uint32_t start24 = 0;
    std::vector<uint32_t> classes24;
    /// Format 4: sorted 24-bit ranges.
    std::vector<ClassRangeRecord2> ranges24;

    ClassDef() = default;

    /// Port of `ClassDef::new`.
    static ClassDef new_(std::span<const uint8_t> data);

    [[nodiscard]] bool is_none() const { return kind == Kind::None; }

    /// Port of `ClassDef::get`: the class of `gid`, 0 when unlisted.
    [[nodiscard]] uint32_t get(uint32_t gid) const;
};

} // namespace harfrust::ot
