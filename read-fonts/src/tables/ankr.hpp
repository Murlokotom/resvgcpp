// Port of read-fonts-0.47.0/src/tables/ankr.rs (+
// generated/generated_ankr.rs).
//
// The `ankr` table gives per-glyph anchor points, which AAT `curs`/`morx` use
// for cursive attachment. Only the AAT engine reads it.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::ankr {

/// Port of `AnchorPoint`.
struct AnchorPoint {
    int16_t x = 0;
    int16_t y = 0;
};

/// Port of `Ankr`.
class Ankr {
public:
    /// Port of `Ankr::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("ankr");
    /// Port of `Ankr::MIN_SIZE`: version, flags, lookup offset, glyph data offset.
    static constexpr size_t MIN_SIZE = 12;

    static std::optional<Ankr> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Ankr ankr;
        ankr.data_ = data;
        return ankr;
    }

    uint16_t version() const { return *data_.read_u16(0); }
    uint16_t flags() const { return *data_.read_u16(2); }
    uint32_t lookup_table_offset() const { return *data_.read_u32(4); }
    uint32_t glyph_data_table_offset() const { return *data_.read_u32(8); }

    /// Port of `Ankr::anchor_points`: the entry for `glyph_id`, through the
    /// lookup table, or `nullopt` when the glyph has none.
    ///
    /// The lookup is `aat::LookupU16` (format 0/2/4/6/8), which is shared with
    /// `morx`; the port reads the same formats inline for now, since only this
    /// table needs the u16 variant without cover values.
    std::optional<std::vector<AnchorPoint>> anchor_points(uint32_t glyph_id) const {
        if (glyph_id > 0xFFFF) return std::nullopt;
        const auto entry_offset = lookup_u16(lookup_table_offset(), uint16_t(glyph_id));
        if (!entry_offset.has_value()) return std::nullopt;

        const size_t base = size_t(glyph_data_table_offset()) + *entry_offset;
        const auto num_points = data_.read_u32(base);
        if (!num_points.has_value()) return std::nullopt;

        std::vector<AnchorPoint> out;
        out.reserve(*num_points);
        for (uint32_t i = 0; i < *num_points; ++i) {
            const size_t at = base + 4 + size_t(i) * 4;
            const auto x = data_.read_i16(at);
            const auto y = data_.read_i16(at + 2);
            if (!x.has_value() || !y.has_value()) break;
            out.push_back(AnchorPoint{*x, *y});
        }
        return out;
    }

private:
    /// Port of `aat::LookupU16::value` for the formats this table uses.
    std::optional<uint16_t> lookup_u16(uint32_t base, uint16_t glyph) const {
        const auto format = data_.read_u16(base);
        if (!format.has_value()) return std::nullopt;
        switch (*format) {
            case 0:  // simple array of u16, indexed by glyph
                return data_.read_u16(base + 2 + size_t(glyph) * 2);
            case 2: {  // segments: last glyph, first glyph, then value offsets
                const auto bin_search = data_.read_u16(base + 2);
                if (!bin_search.has_value() || *bin_search == 0) {
                    // Linear scan over the segments.
                    for (size_t i = 0;; ++i) {
                        const auto last = data_.read_u16(base + 4 + i * 6);
                        const auto first = data_.read_u16(base + 6 + i * 6);
                        if (!last.has_value() || !first.has_value()) return std::nullopt;
                        if (glyph <= *last && glyph >= *first) {
                            const auto value = data_.read_u16(base + 8 + i * 6);
                            if (!value.has_value()) return std::nullopt;
                            if (*value == 0) return std::nullopt;
                            return uint16_t(base + *value);
                        }
                        if (*last == 0xFFFF) return std::nullopt;
                    }
                }
                return std::nullopt;
            }
            default:
                return std::nullopt;
        }
    }

    FontData data_;
};

} // namespace read_fonts::tables::ankr
