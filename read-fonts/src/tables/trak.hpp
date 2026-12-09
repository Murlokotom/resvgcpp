// Port of read-fonts-0.47.0/src/tables/trak.rs (+
// generated/generated_trak.rs).
//
// The Apple `trak` table holds per-size tracking values; `harfrust` applies it
// when the caller passes a point size. Nothing outside AAT reads it.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::trak {

/// Port of `TrackTableEntry`.
struct TrackTableEntry {
    /// Track value for this record, as a 16.16 fixed number's raw bits.
    int32_t track = 0;
    uint16_t name_index = 0;
    uint16_t offset = 0;
};

/// Port of `TrackData`: one direction's tracking data.
struct TrackData {
    uint16_t n_tracks = 0;
    uint16_t n_sizes = 0;
    uint32_t size_table_offset = 0;
    std::vector<TrackTableEntry> entries;

    /// Port of `TrackData::size_table`: the per-size values.
    std::vector<int32_t> size_table(const FontData& data) const {
        std::vector<int32_t> out;
        out.reserve(n_sizes);
        for (uint16_t i = 0; i < n_sizes; ++i) {
            const auto v = data.read_i32(size_table_offset + size_t(i) * 4);
            if (!v.has_value()) break;
            out.push_back(*v);
        }
        return out;
    }

    /// Port of `TrackTableEntry::per_size_values`.
    std::vector<int16_t> per_size_values(const FontData& data, const TrackTableEntry& entry) const {
        std::vector<int16_t> out;
        out.reserve(n_sizes);
        for (uint16_t i = 0; i < n_sizes; ++i) {
            const auto v = data.read_i16(entry.offset + size_t(i) * 2);
            if (!v.has_value()) break;
            out.push_back(*v);
        }
        return out;
    }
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
    std::optional<uint16_t> horiz_offset() const { return data_.read_u16(6); }
    /// `vert_offset` is nullable: 0 means absent.
    std::optional<uint16_t> vert_offset() const { return data_.read_u16(8); }

    /// Port of `Trak::horiz`/`vert`: the `TrackData` at an offset.
    std::optional<TrackData> track_data(uint16_t offset) const {
        if (offset == 0) return std::nullopt;
        TrackData out;
        const auto n_tracks = data_.read_u16(offset);
        const auto n_sizes = data_.read_u16(offset + 2);
        const auto size_offset = data_.read_u32(offset + 4);
        if (!n_tracks.has_value() || !n_sizes.has_value() || !size_offset.has_value()) {
            return std::nullopt;
        }
        out.n_tracks = *n_tracks;
        out.n_sizes = *n_sizes;
        out.size_table_offset = *size_offset;
        for (uint16_t i = 0; i < *n_tracks; ++i) {
            const size_t at = offset + 8 + size_t(i) * 8;
            const auto track = data_.read_i32(at);
            const auto name = data_.read_u16(at + 4);
            const auto entry_offset = data_.read_u16(at + 6);
            if (!track.has_value() || !name.has_value() || !entry_offset.has_value()) break;
            out.entries.push_back(TrackTableEntry{*track, *name, *entry_offset});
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
