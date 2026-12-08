// Port of harfrust-0.16.1/src/ot/lookup/coverage.rs (the readers).

#include "ot/lookup/coverage.hpp"

namespace harfrust::ot {

namespace {

uint16_t read_u16(std::span<const uint8_t> b, size_t at) {
    return uint16_t((uint32_t(b[at]) << 8) | uint32_t(b[at + 1]));
}

uint32_t read_u24(std::span<const uint8_t> b, size_t at) {
    return (uint32_t(b[at]) << 16) | (uint32_t(b[at + 1]) << 8) | uint32_t(b[at + 2]);
}

} // namespace

Coverage Coverage::new_(std::span<const uint8_t> data) {
    // Port of `Coverage::new`: the format is the first u16, then a count, then
    // the records. Anything unreadable degrades to `None`, which covers nothing.
    if (data.size() < 4) return Coverage{};

    const uint16_t format = read_u16(data, 0);
    const uint16_t count = read_u16(data, 2);

    Coverage out;
    switch (format) {
        case 1: {
            auto records = detail::decode_records<uint16_t>(
                data, 4, count, 2, [](std::span<const uint8_t> r) { return read_u16(r, 0); });
            if (!records) return Coverage{};
            out.kind = Kind::Glyphs;
            out.glyphs = std::move(*records);
            return out;
        }
        case 2: {
            auto records = detail::decode_records<RangeRecord>(
                data, 4, count, 6, [](std::span<const uint8_t> r) {
                    return RangeRecord{read_u16(r, 0), read_u16(r, 2), read_u16(r, 4)};
                });
            if (!records) return Coverage{};
            out.kind = Kind::Ranges;
            out.ranges = std::move(*records);
            return out;
        }
        case 3: {
            auto records = detail::decode_records<uint32_t>(
                data, 4, count, 3, [](std::span<const uint8_t> r) { return read_u24(r, 0); });
            if (!records) return Coverage{};
            out.kind = Kind::Glyphs24;
            out.glyphs24 = std::move(*records);
            return out;
        }
        case 4: {
            auto records = detail::decode_records<RangeRecord2>(
                data, 4, count, 9, [](std::span<const uint8_t> r) {
                    return RangeRecord2{read_u24(r, 0), read_u24(r, 3), read_u24(r, 6)};
                });
            if (!records) return Coverage{};
            out.kind = Kind::Ranges24;
            out.ranges24 = std::move(*records);
            return out;
        }
        default:
            return Coverage{};
    }
}

namespace {

/// Port of `glyphs24_index`.
std::optional<uint32_t> glyphs24_index(const std::vector<uint32_t>& glyphs, uint32_t gid) {
    // `GlyphId24::checked_new` rejects anything past 24 bits.
    if (gid > 0x00FFFFFFu) return std::nullopt;
    const auto it = std::lower_bound(glyphs.begin(), glyphs.end(), gid);
    if (it == glyphs.end() || *it != gid) return std::nullopt;
    return static_cast<uint32_t>(it - glyphs.begin());
}

/// Port of `ranges24_index`.
std::optional<uint32_t> ranges24_index(std::span<const RangeRecord2> ranges, uint32_t gid) {
    const RangeRecord2* range = detail::find_range<RangeRecord2>(
        ranges, gid,
        [](const RangeRecord2& r) { return std::pair<uint32_t, uint32_t>{r.start_glyph_id, r.end_glyph_id}; });
    if (range == nullptr) return std::nullopt;

    const uint64_t index =
        uint64_t(range->start_coverage_index) + uint64_t(gid - range->start_glyph_id);
    // `(index <= Uint24::MAX).then_some(index)`
    if (index > 0x00FFFFFFu) return std::nullopt;
    return static_cast<uint32_t>(index);
}

} // namespace

std::optional<uint32_t> Coverage::get(uint32_t gid) const {
    switch (kind) {
        case Kind::None:
            return std::nullopt;

        case Kind::Glyphs: {
            // `GlyphId16::try_from` fails past u16::MAX.
            if (gid > 0xFFFFu) return std::nullopt;
            const uint16_t g = static_cast<uint16_t>(gid);
            const auto it = std::lower_bound(glyphs.begin(), glyphs.end(), g);
            if (it == glyphs.end() || *it != g) return std::nullopt;
            return static_cast<uint32_t>(it - glyphs.begin());
        }

        case Kind::Ranges: {
            if (gid > 0xFFFFu) return std::nullopt;
            const uint16_t g = static_cast<uint16_t>(gid);
            const RangeRecord* range = detail::find_range<RangeRecord>(
                ranges, g,
                [](const RangeRecord& r) {
                    return std::pair<uint16_t, uint16_t>{r.start_glyph_id, r.end_glyph_id};
                });
            if (range == nullptr) return std::nullopt;
            // Subtract first so the index cannot overflow on the way.
            const uint32_t delta = uint32_t(g) - uint32_t(range->start_glyph_id);
            return uint32_t(range->start_coverage_index) + delta;
        }

        case Kind::Glyphs24:
            return glyphs24_index(glyphs24, gid);

        case Kind::Ranges24:
            return ranges24_index(ranges24, gid);
    }
    return std::nullopt;
}

namespace {

uint32_t bits(size_t len) {
    // Port of `u32::BITS - (len as u32).leading_zeros()`.
    if (len == 0) return 0;
    uint32_t value = static_cast<uint32_t>(len);
    uint32_t count = 0;
    while (value != 0) {
        ++count;
        value >>= 1;
    }
    return count;
}

} // namespace

uint32_t Coverage::cost() const {
    switch (kind) {
        case Kind::None: return 0;
        case Kind::Glyphs: return bits(glyphs.size());
        case Kind::Ranges: return bits(ranges.size());
        case Kind::Glyphs24: return bits(glyphs24.size());
        case Kind::Ranges24: return bits(ranges24.size());
    }
    return 0;
}

ClassDef ClassDef::new_(std::span<const uint8_t> data) {
    if (data.size() < 4) return ClassDef{};

    const uint16_t format = read_u16(data, 0);
    const uint16_t count = read_u16(data, 2);

    ClassDef out;
    switch (format) {
        case 1: {
            // Header is startGlyphID (u16) + glyphCount (u16) after the format.
            if (data.size() < 6) return ClassDef{};
            const uint16_t start = read_u16(data, 2);
            const uint16_t glyph_count = read_u16(data, 4);
            auto classes = detail::decode_records<uint16_t>(
                data, 6, glyph_count, 2, [](std::span<const uint8_t> r) { return read_u16(r, 0); });
            if (!classes) return ClassDef{};
            out.kind = Kind::Array;
            out.start = start;
            out.classes = std::move(*classes);
            (void)count;
            return out;
        }
        case 2: {
            auto records = detail::decode_records<ClassRangeRecord>(
                data, 4, count, 6, [](std::span<const uint8_t> r) {
                    return ClassRangeRecord{read_u16(r, 0), read_u16(r, 2), read_u16(r, 4)};
                });
            if (!records) return ClassDef{};
            out.kind = Kind::Ranges;
            out.ranges = std::move(*records);
            return out;
        }
        case 3: {
            // Header is startGlyphID (u24) + glyphCount (u16).
            if (data.size() < 9) return ClassDef{};
            const uint32_t start = read_u24(data, 2);
            const uint16_t glyph_count = read_u16(data, 5);
            auto classes = detail::decode_records<uint32_t>(
                data, 7, glyph_count, 3, [](std::span<const uint8_t> r) { return read_u24(r, 0); });
            if (!classes) return ClassDef{};
            out.kind = Kind::Array24;
            out.start24 = start;
            out.classes24 = std::move(*classes);
            return out;
        }
        case 4: {
            auto records = detail::decode_records<ClassRangeRecord2>(
                data, 4, count, 8, [](std::span<const uint8_t> r) {
                    return ClassRangeRecord2{read_u24(r, 0), read_u24(r, 3), read_u16(r, 6)};
                });
            if (!records) return ClassDef{};
            out.kind = Kind::Ranges24;
            out.ranges24 = std::move(*records);
            return out;
        }
        default:
            return ClassDef{};
    }
}

uint32_t ClassDef::get(uint32_t gid) const {
    switch (kind) {
        case Kind::None:
            return 0;

        case Kind::Array: {
            if (gid < uint32_t(start)) return 0;
            const size_t index = size_t(gid - uint32_t(start));
            if (index >= classes.size()) return 0;
            return classes[index];
        }

        case Kind::Ranges: {
            if (gid > 0xFFFFu) return 0;
            const uint16_t g = static_cast<uint16_t>(gid);
            const ClassRangeRecord* range = detail::find_range<ClassRangeRecord>(
                ranges, g,
                [](const ClassRangeRecord& r) {
                    return std::pair<uint16_t, uint16_t>{r.start_glyph_id, r.end_glyph_id};
                });
            return range == nullptr ? 0u : uint32_t(range->klass);
        }

        case Kind::Array24: {
            if (gid < start24) return 0;
            const size_t index = size_t(gid - start24);
            if (index >= classes24.size()) return 0;
            return classes24[index];
        }

        case Kind::Ranges24: {
            const ClassRangeRecord2* range = detail::find_range<ClassRangeRecord2>(
                ranges24, gid, [](const ClassRangeRecord2& r) {
                    return std::pair<uint32_t, uint32_t>{r.start_glyph_id, r.end_glyph_id};
                });
            return range == nullptr ? 0u : uint32_t(range->klass);
        }
    }
    return 0;
}

} // namespace harfrust::ot
