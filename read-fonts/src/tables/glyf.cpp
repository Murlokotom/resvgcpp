// Port of read-fonts-0.47.0/src/tables/glyf.rs (data parsing only).

#include "tables/glyf.hpp"

namespace read_fonts::tables::glyf {

namespace {

int16_t be_i16(const uint8_t* p) { return int16_t((uint16_t(p[0]) << 8) | p[1]); }
uint16_t be_u16(const uint8_t* p) { return uint16_t((uint16_t(p[0]) << 8) | p[1]); }

bool read_u16(std::span<const uint8_t> d, size_t off, uint16_t& out) {
    if (off > d.size() || d.size() - off < 2) return false;
    out = be_u16(d.data() + off);
    return true;
}

} // namespace

std::optional<Glyph> Glyph::read(std::span<const uint8_t> data) {
    // Port of `Glyph::read`: the 10-byte header, then the body.
    if (data.size() < 10) return std::nullopt;

    Glyph g;
    g.data_ = data;
    g.number_of_contours_ = be_i16(data.data());
    g.x_min_ = be_i16(data.data() + 2);
    g.y_min_ = be_i16(data.data() + 4);
    g.x_max_ = be_i16(data.data() + 6);
    g.y_max_ = be_i16(data.data() + 8);

    if (!g.is_composite()) {
        // `end_pts_of_contours` is a `LazyArray16` at offset 10.
        const uint16_t count = uint16_t(g.number_of_contours_);
        const size_t needed = 10 + size_t(count) * 2;
        if (data.size() < needed) return std::nullopt;
        g.end_pts_.reserve(count);
        for (uint16_t i = 0; i < count; ++i) g.end_pts_.push_back(be_u16(data.data() + 10 + i * 2));
    }
    return g;
}

size_t Glyph::num_points() const {
    // Port of `SimpleGlyph::num_points`.
    if (end_pts_.empty()) return 0;
    return size_t(end_pts_.back()) + 1;
}

std::vector<Component> Glyph::components() const {
    // Port of `CompositeGlyph::components`.
    std::vector<Component> out;
    const auto d = component_data();
    size_t pos = 0;
    bool done = false;

    auto read_u8 = [&](uint8_t& v) {
        if (pos >= d.size()) return false;
        v = d[pos++];
        return true;
    };
    auto read_u16v = [&](uint16_t& v) {
        if (pos + 2 > d.size()) return false;
        v = be_u16(d.data() + pos);
        pos += 2;
        return true;
    };

    while (!done) {
        uint16_t flags = 0;
        if (!read_u16v(flags)) break;
        Component c;
        c.flags.bits = flags;

        if (c.flags.contains(CompositeGlyphFlags::GID_IS_24_BIT)) {
            if (pos + 3 > d.size()) break;
            c.glyph = GlyphId{uint32_t((uint32_t(d[pos]) << 16) | (uint32_t(d[pos + 1]) << 8) |
                                       uint32_t(d[pos + 2]))};
            pos += 3;
        } else {
            uint16_t gid = 0;
            if (!read_u16v(gid)) break;
            c.glyph = GlyphId{uint32_t(gid)};
        }

        const bool args_are_words = c.flags.contains(CompositeGlyphFlags::ARG_1_AND_2_ARE_WORDS);
        const bool args_are_xy = c.flags.contains(CompositeGlyphFlags::ARGS_ARE_XY_VALUES);
        if (args_are_xy) {
            if (args_are_words) {
                uint16_t x = 0, y = 0;
                if (!read_u16v(x) || !read_u16v(y)) break;
                c.anchor = Anchor::offset(int16_t(x), int16_t(y));
            } else {
                uint8_t x = 0, y = 0;
                if (!read_u8(x) || !read_u8(y)) break;
                c.anchor = Anchor::offset(int8_t(x), int8_t(y));
            }
        } else {
            if (args_are_words) {
                uint16_t b = 0, comp = 0;
                if (!read_u16v(b) || !read_u16v(comp)) break;
                c.anchor = Anchor::point(b, comp);
            } else {
                uint8_t b = 0, comp = 0;
                if (!read_u8(b) || !read_u8(comp)) break;
                c.anchor = Anchor::point(b, comp);
            }
        }

        c.transform = Transform{};
        if (c.flags.contains(CompositeGlyphFlags::WE_HAVE_A_SCALE)) {
            uint16_t v = 0;
            if (!read_u16v(v)) break;
            c.transform.xx = F2Dot14::from_bits(int16_t(v));
            c.transform.yy = c.transform.xx;
        } else if (c.flags.contains(CompositeGlyphFlags::WE_HAVE_AN_X_AND_Y_SCALE)) {
            uint16_t xx = 0, yy = 0;
            if (!read_u16v(xx) || !read_u16v(yy)) break;
            c.transform.xx = F2Dot14::from_bits(int16_t(xx));
            c.transform.yy = F2Dot14::from_bits(int16_t(yy));
        } else if (c.flags.contains(CompositeGlyphFlags::WE_HAVE_A_TWO_BY_TWO)) {
            uint16_t xx = 0, yx = 0, xy = 0, yy = 0;
            if (!read_u16v(xx) || !read_u16v(yx) || !read_u16v(xy) || !read_u16v(yy)) break;
            c.transform.xx = F2Dot14::from_bits(int16_t(xx));
            c.transform.yx = F2Dot14::from_bits(int16_t(yx));
            c.transform.xy = F2Dot14::from_bits(int16_t(xy));
            c.transform.yy = F2Dot14::from_bits(int16_t(yy));
        }

        done = !c.flags.contains(CompositeGlyphFlags::MORE_COMPONENTS);
        out.push_back(c);
    }

    return out;
}

bool Glyph::has_overlapping_contours() const {
    // Port of `SimpleGlyph::has_overlapping_contours`, which reads its
    // `glyph_data()` at offset 0. For a simple glyph Rust's `glyph_data()` is
    // the slice *after* the header, contour ends, instruction length and
    // instructions, i.e. the first flag byte. This port's `data_` is the whole
    // glyph, so the same byte is header + end_pts + 2 + instructions.
    if (number_of_contours_ < 0) return false;
    const size_t body_start = 10 + end_pts_.size() * 2;
    const auto instr_len = read_fonts::be_u16(data_, body_start);
    if (!instr_len) return false;
    const size_t flags_at = body_start + 2 + size_t(*instr_len);
    if (flags_at >= data_.size()) return false;
    return SimpleGlyphFlags{data_[flags_at]}.contains(SimpleGlyphFlags::OVERLAP_SIMPLE);
}

bool Glyph::read_points(std::vector<Point<int32_t>>& points,
                        std::vector<PointFlags>& flags) const {
    // Port of `SimpleGlyph::read_points_fast`, exactly including the
    // "read over all remaining data" flag scan and the wrapping adds.
    const size_t n_points = num_points();
    points.assign(n_points, Point<int32_t>{});
    flags.assign(n_points, PointFlags{});

    const auto data = glyph_data();
    // `glyph_data()` is the bytes after the 10-byte header.
    const size_t header = 10;
    const size_t end_pts_bytes = end_pts_.size() * 2;
    const size_t body_start = header + end_pts_bytes;
    if (body_start > data.size()) {
        // Instruction length still has to be skipped; without it there is
        // nothing to read, which Rust reports as an error.
        return false;
    }
    uint16_t instr_len = 0;
    if (!read_u16(data, body_start, instr_len)) return false;
    size_t pos = body_start + 2 + instr_len;
    if (pos > data.size()) return false;

    if (n_points == 0) return true;

    // Flags: read until every point has one, honouring the repeat flag.
    size_t i = 0;
    while (pos < data.size() && i < n_points) {
        const uint8_t flag_bits = data[pos++];
        if (SimpleGlyphFlags{flag_bits}.contains(SimpleGlyphFlags::REPEAT_FLAG)) {
            if (pos >= data.size()) return false;
            const size_t repeat = size_t(data[pos++]) + 1;
            const size_t count = std::min(repeat, n_points - i);
            for (size_t k = 0; k < count; ++k) flags[i + k].bits = flag_bits;
            i += count;
        } else {
            flags[i].bits = flag_bits;
            i++;
        }
    }
    if (i != n_points) return false;

    // Coordinates start right after the flag run.
    size_t cpos = pos;
    auto next_byte = [&](uint8_t& v) {
        if (cpos >= data.size()) return false;
        v = data[cpos++];
        return true;
    };

    int32_t x = 0;
    for (size_t k = 0; k < n_points; ++k) {
        const auto flag = SimpleGlyphFlags{flags[k].bits};
        int32_t delta = 0;
        if (flag.contains(SimpleGlyphFlags::X_SHORT_VECTOR)) {
            uint8_t v = 0;
            if (!next_byte(v)) return false;
            delta = int32_t(v);
            if (!flag.contains(SimpleGlyphFlags::X_IS_SAME_OR_POSITIVE_X_SHORT_VECTOR)) delta = -delta;
        } else if (!flag.contains(SimpleGlyphFlags::X_IS_SAME_OR_POSITIVE_X_SHORT_VECTOR)) {
            uint8_t hi = 0, lo = 0;
            if (!next_byte(hi) || !next_byte(lo)) return false;
            delta = int32_t(int16_t((uint16_t(hi) << 8) | lo));
        }
        x = int32_t(uint32_t(x) + uint32_t(delta));
        points[k].x = x;
    }

    int32_t y = 0;
    for (size_t k = 0; k < n_points; ++k) {
        const auto flag = SimpleGlyphFlags{flags[k].bits};
        int32_t delta = 0;
        if (flag.contains(SimpleGlyphFlags::Y_SHORT_VECTOR)) {
            uint8_t v = 0;
            if (!next_byte(v)) return false;
            delta = int32_t(v);
            if (!flag.contains(SimpleGlyphFlags::Y_IS_SAME_OR_POSITIVE_Y_SHORT_VECTOR)) delta = -delta;
        } else if (!flag.contains(SimpleGlyphFlags::Y_IS_SAME_OR_POSITIVE_Y_SHORT_VECTOR)) {
            uint8_t hi = 0, lo = 0;
            if (!next_byte(hi) || !next_byte(lo)) return false;
            delta = int32_t(int16_t((uint16_t(hi) << 8) | lo));
        }
        y = int32_t(uint32_t(y) + uint32_t(delta));
        points[k].y = y;
        // Drop everything but the curve bits, as Rust does.
        flags[k].bits &= PointFlags::CURVE_MASK;
    }

    return true;
}

Loca Loca::read(const read_fonts::FontData& data, bool is_long) {
    // Port of `Loca::read_with_args`: `read_array(0..len)` for the chosen
    // element width. A length that is not a multiple of the element size is
    // `InvalidArrayLen`, and Rust then reports the table as unreadable, so the
    // port records that instead of silently dropping the tail.
    Loca l;
    l.data_ = data;
    l.is_long_ = is_long;
    l.invalid_ = data.len() % (is_long ? 4 : 2) != 0;
    return l;
}

size_t Loca::len() const {
    // Port of `Loca::len`: `data.len().saturating_sub(1)` in elements.
    if (invalid_) return 0;
    const size_t elem = is_long_ ? 4 : 2;
    const size_t count = data_.len() / elem;
    return count == 0 ? 0 : count - 1;
}

std::optional<uint32_t> Loca::get_raw(size_t idx) const {
    // Port of `Loca::get_raw`: `Short` scales by two, `Long` is direct.
    if (invalid_) return std::nullopt;
    if (is_long_) {
        const auto v = data_.read_u32(idx * 4);
        if (!v) return std::nullopt;
        return *v;
    }
    const auto v = data_.read_u16(idx * 2);
    if (!v) return std::nullopt;
    return uint32_t(*v) * 2;
}

std::optional<LocaGlyph> Loca::get(GlyphId gid, const Glyf& glyf) const {
    const size_t idx = size_t(gid.to_u32());
    const auto start = get_raw(idx);
    const auto end = get_raw(idx + 1);
    if (!start || !end) return std::nullopt;
    if (*start == *end) {
        // Port of `LocaGlyph::Empty`: the glyph has no outline, which is a
        // successful lookup.
        return LocaGlyph{true, Glyph{}};
    }
    const auto data = glyf.offset_data().slice(*start, *end);
    if (!data) return std::nullopt;
    auto glyph = Glyph::read(data->bytes());
    if (!glyph) return std::nullopt;
    return LocaGlyph{false, std::move(*glyph)};
}

} // namespace read_fonts::tables::glyf
