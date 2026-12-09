// Port of read-fonts-0.47.0/src/tables/trak.rs (+
// generated/generated_trak.rs).
//
// The Apple `trak` table holds per-size tracking values; `harfrust` applies it
// when the caller passes a point size. Nothing outside AAT reads it.
//
// Upstream's accessors are all-or-nothing (`read_array().ok()`), so every
// subtable here returns `std::optional`: a truncated `trak` is a broken font
// rather than a shorter table, and `get_tracking` maps the failure to 0.0.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::trak {

/// Port of `TrackTableEntry`: one track's record in a `TrackData`.
struct TrackTableEntry {
    /// Track value for this record, as a 16.16 fixed number's raw bits.
    int32_t track = 0;
    uint16_t name_index = 0;
    /// Offset from this `TrackData`'s start to the per-size values.
    uint16_t offset = 0;
};

/// Port of `TrackData`: one direction's tracking data.
///
/// `size_table()` and `per_size_values()` take the whole `trak` table's bytes
/// because their offsets are relative to the table start, not to this record;
/// upstream passes `Trak::offset_data()` for the same reason.
struct TrackData {
    uint16_t n_tracks = 0;
    uint16_t n_sizes = 0;
    /// Offset from the table start to the size subtable.
    uint32_t size_table_offset = 0;

    /// Port of `TrackData::size_table`: the point sizes, as 16.16 fixed bits.
    std::optional<std::vector<int32_t>> size_table(const FontData& data) const {
        if (data.len() < size_table_offset) return std::nullopt;
        if (uint64_t(n_sizes) * 4 > uint64_t(data.len()) - size_table_offset) return std::nullopt;
        std::vector<int32_t> out;
        out.reserve(n_sizes);
        for (uint16_t i = 0; i < n_sizes; ++i) {
            out.push_back(*data.read_i32(size_table_offset + size_t(i) * 4));
        }
        return out;
    }

    /// Port of `TrackData::track_table`: the `n_tracks` records that follow the
    /// 8-byte header.
    ///
    /// Upstream reads them from the table bytes at that point, which `read` has
    /// already validated, so this hands back the parsed records.
    const std::vector<TrackTableEntry>& track_table(const FontData& data) const {
        (void)data;
        return entries;
    }

    /// Port of `TrackTableEntry::per_size_values`.
    std::optional<std::vector<int16_t>> per_size_values(const FontData& data,
                                                        const TrackTableEntry& entry) const {
        if (data.len() < entry.offset) return std::nullopt;
        if (uint64_t(n_sizes) * 2 > uint64_t(data.len()) - entry.offset) return std::nullopt;
        std::vector<int16_t> out;
        out.reserve(n_sizes);
        for (uint16_t i = 0; i < n_sizes; ++i) {
            out.push_back(*data.read_i16(entry.offset + size_t(i) * 2));
        }
        return out;
    }

    /// The records parsed by `Trak::track_data`; `track_table()` returns them
    /// because the offsets are relative to this record, not to the table.
    std::vector<TrackTableEntry> entries;
};

/// Port of `Trak`.
class Trak {
public:
    /// Port of `Trak::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("trak");
    /// Port of `Trak::MIN_SIZE`: version, format, two offsets, reserved.
    static constexpr size_t MIN_SIZE = 12;

    static std::optional<Trak> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Trak trak;
        trak.data_ = data;
        return trak;
    }

    uint32_t version() const { return *data_.read_u32(0); }
    uint16_t format() const { return *data_.read_u16(4); }
    /// `horiz_offset` is nullable: 0 means absent.
    std::optional<uint16_t> horiz_offset() const {
        const auto v = data_.read_u16(6);
        if (!v.has_value() || *v == 0) return std::nullopt;
        return v;
    }
    /// `vert_offset` is nullable: 0 means absent.
    std::optional<uint16_t> vert_offset() const {
        const auto v = data_.read_u16(8);
        if (!v.has_value() || *v == 0) return std::nullopt;
        return v;
    }

    /// Port of `Trak::offset_data`: the table's own bytes, which `TrackData`'s
    /// sub-offsets are relative to.
    [[nodiscard]] const FontData& offset_data() const { return data_; }

    /// Port of `Trak::horiz`/`vert`: the `TrackData` at an offset.
    ///
    /// Upstream's `resolve` reads a `TrackData` at the offset and fails on a
    /// short table; the record array is read as part of that, so a `TrackData`
    /// whose records do not fit gives no `TrackData` at all.
    std::optional<TrackData> track_data(uint16_t offset) const {
        if (offset == 0) return std::nullopt;
        // `TrackData::MIN_SIZE` is the 8-byte header.
        if (data_.len() < size_t(offset) + 8) return std::nullopt;
        const auto n_tracks = data_.read_u16(offset);
        const auto n_sizes = data_.read_u16(offset + 2);
        const auto size_offset = data_.read_u32(offset + 4);
        if (!n_tracks.has_value() || !n_sizes.has_value() || !size_offset.has_value()) {
            return std::nullopt;
        }
        // `track_table_byte_range()`: `n_tracks * 8` bytes right after the
        // header, and `read_array` fails if they are not all there.
        const uint64_t start = uint64_t(offset) + 8;
        if (uint64_t(*n_tracks) * 8 > uint64_t(data_.len()) - start) return std::nullopt;

        TrackData out;
        out.n_tracks = *n_tracks;
        out.n_sizes = *n_sizes;
        out.size_table_offset = *size_offset;
        out.entries.reserve(*n_tracks);
        for (uint16_t i = 0; i < *n_tracks; ++i) {
            const size_t at = start + size_t(i) * 8;
            out.entries.push_back(TrackTableEntry{*data_.read_i32(at), *data_.read_u16(at + 4),
                                                  *data_.read_u16(at + 6)});
        }
        return out;
    }

    std::optional<TrackData> horiz() const {
        const auto offset = horiz_offset();
        return offset.has_value() ? track_data(*offset) : std::nullopt;
    }
    std::optional<TrackData> vert() const {
        const auto offset = vert_offset();
        return offset.has_value() ? track_data(*offset) : std::nullopt;
    }

private:
    FontData data_;
};

} // namespace read_fonts::tables::trak
