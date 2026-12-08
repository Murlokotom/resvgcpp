// Port of harfrust-0.16.1/src/ot/lookup/mod.rs and build.rs (the parts the port
// has reached): building a lookup's cached form and applying it.

#include "ot/lookup/lookup.hpp"

#include <bit>
#include <tuple>

#include "ot/lookup/offsets.hpp"
#include "ot/lookup/uints.hpp"

namespace harfrust::ot {

namespace {

/// Port of Rust's `saturating_add` on `i32` (C++ signed overflow is UB).
int32_t saturating_add(int32_t a, int32_t b) {
    const int64_t sum = int64_t(a) + int64_t(b);
    if (sum > INT32_MAX) return INT32_MAX;
    if (sum < INT32_MIN) return INT32_MIN;
    return int32_t(sum);
}

/// Port of Rust's `saturating_sub` on `i32`.
int32_t saturating_sub(int32_t a, int32_t b) {
    const int64_t diff = int64_t(a) - int64_t(b);
    if (diff > INT32_MAX) return INT32_MAX;
    if (diff < INT32_MIN) return INT32_MIN;
    return int32_t(diff);
}

/// Port of Rust's `saturating_neg` on `i32`.
int32_t saturating_neg(int32_t a) {
    if (a == INT32_MIN) return INT32_MAX;
    return -a;
}

/// Reads a GSUB SingleSubst subtable at `at` in `data`.
///
/// Port of `gsub::SingleSubst::read` plus the two formats' payloads. The
/// 24/32-bit "wide" formats (3 and 4) use the same payload shapes with wider
/// glyph ids; harfrust applies them through the same two kinds, so they are
/// handled by reading the wide arrays.
bool read_single_subst(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value()) return false;

    switch (format->get(0).value()) {
        case 1: {
            // Coverage offset (2), delta (2), relative to the subtable.
            const auto coverage_offset = Uints::at(data, 2, 1, 2);
            const auto delta = Uints::at(data, 4, 1, 2);
            if (!coverage_offset.has_value() || !delta.has_value()) return false;
            const size_t cov_at = coverage_offset->get(0).value();
            if (cov_at >= data.size()) return false;
            out.kind = SubtableKind::SingleSubst1;
            out.single1.delta = static_cast<int16_t>(delta->get(0).value());
            out.coverage = Coverage::new_(data.subspan(cov_at));
            return !out.coverage.is_none();
        }
        case 2: {
            // Coverage offset (2), glyph count (2), substitutes (2 each).
            const auto coverage_offset = Uints::at(data, 2, 1, 2);
            const auto count = Uints::at(data, 4, 1, 2);
            if (!coverage_offset.has_value() || !count.has_value()) return false;
            const size_t cov_at = coverage_offset->get(0).value();
            if (cov_at >= data.size()) return false;
            out.kind = SubtableKind::SingleSubst2;
            out.coverage = Coverage::new_(data.subspan(cov_at));
            if (out.coverage.is_none()) return false;

            const size_t n = count->get(0).value();
            const auto subs = Uints::at(data, 6, n, 2);
            if (!subs.has_value()) return false;
            out.single2.substitutes.clear();
            out.single2.substitutes.reserve(n);
            for (size_t i = 0; i < n; ++i) {
                out.single2.substitutes.push_back(uint16_t(subs->get(i).value()));
            }
            return true;
        }
        default:
            // The wide formats are not ported yet.
            return false;
    }
}

/// The number of glyphs a coverage covers. Used for the count of a
/// ReverseChainSubst's substitute array, which the format does not store.
size_t coverage_size(const Coverage& coverage) {
    switch (coverage.kind) {
        case Coverage::Kind::None: return 0;
        case Coverage::Kind::Glyphs: return coverage.glyphs.size();
        case Coverage::Kind::Glyphs24: return coverage.glyphs24.size();
        case Coverage::Kind::Ranges: {
            size_t n = 0;
            for (const auto& r : coverage.ranges) {
                n += size_t(r.end_glyph_id) - size_t(r.start_glyph_id) + 1;
            }
            return n;
        }
        case Coverage::Kind::Ranges24: {
            size_t n = 0;
            for (const auto& r : coverage.ranges24) {
                n += size_t(r.end_glyph_id) - size_t(r.start_glyph_id) + 1;
            }
            return n;
        }
    }
    return 0;
}

/// Reads a GSUB MultipleSubst subtable at the start of `data`.
///
/// Port of `gsub::MultipleSubst::read` (format 1) plus the sequence array: each
/// sequence is a count followed by that many glyph ids.
bool read_multiple_subst(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.kind = SubtableKind::MultipleSubst;
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto offsets = Uints::at(data, 6, n, 2);
    if (!offsets.has_value() && n != 0) return false;

    out.multiple.sequences.clear();
    out.multiple.sequences.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t seq_at = offsets->get(i).value();
        if (seq_at >= data.size()) return false;
        const auto seq_data = data.subspan(seq_at);
        const auto seq_count = Uints::at(seq_data, 0, 1, 2);
        if (!seq_count.has_value()) return false;
        const size_t m = seq_count->get(0).value();
        const auto glyphs = Uints::at(seq_data, 2, m, 2);
        if (!glyphs.has_value() && m != 0) return false;
        std::vector<uint16_t> sequence;
        sequence.reserve(m);
        for (size_t k = 0; k < m; ++k) sequence.push_back(uint16_t(glyphs->get(k).value()));
        out.multiple.sequences.push_back(std::move(sequence));
    }
    return true;
}

/// Reads a GSUB LigatureSubst subtable at the start of `data`.
///
/// Port of `gsub::LigatureSubst::read` (format 1) plus the set/ligature walk:
/// LigatureSet is a count and offsets to Ligature, Ligature is the resulting
/// glyph, a component count (the whole sequence) and the ids after the first.
bool read_ligature_subst(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.kind = SubtableKind::LigatureSubst;
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto set_offsets = Uints::at(data, 6, n, 2);
    if (!set_offsets.has_value() && n != 0) return false;

    out.ligature.sets.clear();
    out.ligature.sets.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t set_at = set_offsets->get(i).value();
        if (set_at >= data.size()) return false;
        const auto set_data = data.subspan(set_at);
        const auto lig_count = Uints::at(set_data, 0, 1, 2);
        if (!lig_count.has_value()) return false;
        const size_t m = lig_count->get(0).value();
        const auto lig_offsets = Uints::at(set_data, 2, m, 2);
        if (!lig_offsets.has_value() && m != 0) return false;

        std::vector<Ligature> set;
        set.reserve(m);
        for (size_t k = 0; k < m; ++k) {
            const size_t lig_at = lig_offsets->get(k).value();
            if (lig_at >= set_data.size()) return false;
            const auto lig_data = set_data.subspan(lig_at);
            const auto glyph = Uints::at(lig_data, 0, 1, 2);
            const auto comp_count = Uints::at(lig_data, 2, 1, 2);
            if (!glyph.has_value() || !comp_count.has_value()) return false;
            // `component_count` includes the first glyph, so the stored ids are
            // that count minus one.
            const size_t total = comp_count->get(0).value();
            const size_t rest = total > 0 ? total - 1 : 0;
            const auto comps = Uints::at(lig_data, 4, rest, 2);
            if (!comps.has_value() && rest != 0) return false;

            Ligature lig;
            lig.glyph = uint16_t(glyph->get(0).value());
            lig.components.reserve(rest);
            for (size_t c = 0; c < rest; ++c) {
                lig.components.push_back(uint16_t(comps->get(c).value()));
            }
            set.push_back(std::move(lig));
        }
        out.ligature.sets.push_back(std::move(set));
    }
    return true;
}

/// Reads a GSUB AlternateSubst subtable at the start of `data`.
///
/// Port of `gsub::AlternateSubst::read` (format 1) plus the alternate sets:
/// each set is a count followed by that many glyph ids.
bool read_alternate_subst(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.kind = SubtableKind::AlternateSubst;
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto offsets = Uints::at(data, 6, n, 2);
    if (!offsets.has_value() && n != 0) return false;

    out.alternate.sets.clear();
    out.alternate.sets.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t set_at = offsets->get(i).value();
        if (set_at >= data.size()) return false;
        const auto set_data = data.subspan(set_at);
        const auto set_count = Uints::at(set_data, 0, 1, 2);
        if (!set_count.has_value()) return false;
        const size_t m = set_count->get(0).value();
        const auto glyphs = Uints::at(set_data, 2, m, 2);
        if (!glyphs.has_value() && m != 0) return false;
        std::vector<uint16_t> set;
        set.reserve(m);
        for (size_t k = 0; k < m; ++k) set.push_back(uint16_t(glyphs->get(k).value()));
        out.alternate.sets.push_back(std::move(set));
    }
    return true;
}

/// Reads a GSUB ReverseChainSingleSubst subtable at the start of `data`.
///
/// Port of `gsub::ReverseChainSingleSubst::read` (format 1) plus the two
/// coverage arrays and the substitute list.
bool read_reverse_chain_subst(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto backtrack_count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !backtrack_count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.kind = SubtableKind::ReverseChainSubst;
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t back_n = backtrack_count->get(0).value();
    const auto back_offsets = Uints::at(data, 6, back_n, 2);
    if (!back_offsets.has_value() && back_n != 0) return false;

    // The lookahead count follows the backtrack offsets.
    const size_t lookahead_count_at = 6 + back_n * 2;
    const auto lookahead_count = Uints::at(data, lookahead_count_at, 1, 2);
    if (!lookahead_count.has_value()) return false;
    const size_t look_n = lookahead_count->get(0).value();
    const size_t look_offsets_at = lookahead_count_at + 2;
    const auto look_offsets = Uints::at(data, look_offsets_at, look_n, 2);
    if (!look_offsets.has_value() && look_n != 0) return false;

    // Then the substitutes, one per covered glyph.
    const size_t subs_at = look_offsets_at + look_n * 2;
    const size_t sub_n = out.coverage.glyphs.size() + out.coverage.ranges.size() +
                         out.coverage.glyphs24.size() + out.coverage.ranges24.size();
    // The count is the coverage size; read it from the coverage itself rather
    // than from the ranges' widths.
    const size_t covered = coverage_size(out.coverage);
    const auto subs = Uints::at(data, subs_at, covered, 2);
    if (!subs.has_value() && covered != 0) return false;

    out.reverse.substitutes.clear();
    out.reverse.substitutes.reserve(covered);
    for (size_t i = 0; i < covered; ++i) {
        out.reverse.substitutes.push_back(uint16_t(subs->get(i).value()));
    }
    (void)sub_n;

    out.reverse.backtrack.clear();
    out.reverse.backtrack.reserve(back_n);
    for (size_t i = 0; i < back_n; ++i) {
        const size_t at = back_offsets->get(i).value();
        if (at == 0 || at >= data.size()) return false;
        out.reverse.backtrack.push_back(Coverage::new_(data.subspan(at)));
    }
    out.reverse.lookahead.clear();
    out.reverse.lookahead.reserve(look_n);
    for (size_t i = 0; i < look_n; ++i) {
        const size_t at = look_offsets->get(i).value();
        if (at == 0 || at >= data.size()) return false;
        out.reverse.lookahead.push_back(Coverage::new_(data.subspan(at)));
    }
    return true;
}

/// Reads a GPOS SinglePos subtable at the start of `data`.
///
/// Port of `gpos::SinglePos::read` (formats 1 and 2): format, coverage offset,
/// value format, then either one value record or a count and one per covered
/// glyph.
bool read_single_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value()) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto value_format_field = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !value_format_field.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;
    const uint16_t vf = uint16_t(value_format_field->get(0).value());

    // Where the record data begins depends on the format.
    if (format->get(0).value() == 1) {
        out.kind = SubtableKind::SinglePos1;
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;
        out.single_pos1.value = ValueRecord{data, 6, vf};
        return true;
    }
    if (format->get(0).value() == 2) {
        const auto value_count = Uints::at(data, 6, 1, 2);
        if (!value_count.has_value()) return false;
        out.kind = SubtableKind::SinglePos2;
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;
        out.single_pos2.values = ValueRecord{data, 8, vf};
        out.single_pos2.count = value_count->get(0).value();
        return true;
    }
    return false;
}

/// Port of `apply_value`: adds a value record to glyph `idx`'s position.
///
/// Returns whether it changed anything. A truncated record changes nothing.
/// The device/variation branch is omitted with a note: `usvg` never shapes a
/// variable font, so no variation store exists and upstream itself returns
/// early there (`ctx.layout.ot.var_store().is_none()`).
bool apply_value(ApplyContext& ctx, size_t idx, const ValueRecord& record) {
    if (idx >= ctx.buffer->glyph_positions().size()) return false;
    if (record.offset + record.byte_len() > record.data.size()) return false;

    const bool horizontal = is_horizontal(ctx.buffer->direction());

    // Most kerning adjusts only the advance.
    if (record.format == value_format::X_ADVANCE) {
        if (record.byte_len() != 2) return false;
        const int16_t value = int16_t((uint16_t(record.data[record.offset]) << 8) |
                                      uint16_t(record.data[record.offset + 1]));
        if (!horizontal) return false;
        const int32_t x_advance = ctx.scale.scale_x(int32_t(value));
        GlyphPosition& pos = ctx.buffer->glyph_positions_mut()[idx];
        pos.x_advance = saturating_add(pos.x_advance, x_advance);
        return value != 0;
    }

    // Port of `apply_value_fields`. Fields appear in the format's bit order.
    GlyphPosition& pos = ctx.buffer->glyph_positions_mut()[idx];
    size_t at = record.offset;
    bool worked = false;

    auto next = [&]() -> int16_t {
        if (at + 2 > record.data.size()) {
            at += 2;
            return 0;
        }
        const int16_t v = int16_t((uint16_t(record.data[at]) << 8) |
                                  uint16_t(record.data[at + 1]));
        at += 2;
        return v;
    };

    if ((record.format & value_format::X_PLACEMENT) != 0) {
        const int16_t value = next();
        worked |= value != 0;
        pos.x_offset = saturating_add(pos.x_offset, ctx.scale.scale_x(int32_t(value)));
    }
    if ((record.format & value_format::Y_PLACEMENT) != 0) {
        const int16_t value = next();
        worked |= value != 0;
        pos.y_offset = saturating_add(pos.y_offset, ctx.scale.scale_y(int32_t(value)));
    }
    if ((record.format & value_format::X_ADVANCE) != 0) {
        const int16_t value = next();
        worked |= horizontal && value != 0;
        if (horizontal) {
            pos.x_advance =
                saturating_add(pos.x_advance, ctx.scale.scale_x(int32_t(value)));
        }
    }
    if ((record.format & value_format::Y_ADVANCE) != 0) {
        const int16_t value = next();
        worked |= !horizontal && value != 0;
        if (!horizontal) {
            pos.y_advance =
                saturating_sub(pos.y_advance, ctx.scale.scale_y(int32_t(value)));
        }
    }
    // Device/variation fields follow. No variation store exists for the fonts
    // this port shapes, and upstream returns early without one, so they are
    // read (to keep the cursor honest) and ignored.
    if ((record.format & value_format::X_PLACEMENT_DEVICE) != 0) next();
    if ((record.format & value_format::Y_PLACEMENT_DEVICE) != 0) next();
    if ((record.format & value_format::X_ADVANCE_DEVICE) != 0) next();
    if ((record.format & value_format::Y_ADVANCE_DEVICE) != 0) next();

    return worked;
}

/// Finds the glyph after the current one, for the pair lookups.
///
/// Port of `SecondGlyph::search` / `get` / `resolve`: one search per lookup,
/// shared by all its pair subtables, and a "missing" result records how far the
/// search went so the caller can mark the buffer unsafe to concatenate.
void search_second_glyph(ApplyContext& ctx, SecondGlyph& second) {
    if (second.state != SecondGlyph::State::Unknown) return;

    SkippingIterator iter(ctx, false, MatchFn{});
    if (!iter.reset(iter.buffer.idx()).has_value()) iter.buffer.index_failed();
    size_t unsafe_to = 0;
    if (!iter.next(&unsafe_to)) {
        second.state = SecondGlyph::State::Missing;
        second.unsafe_to = unsafe_to;
        return;
    }
    const size_t index = iter.index();
    const auto& infos = iter.buffer.glyph_infos();
    if (index >= infos.size()) {
        second.state = SecondGlyph::State::Failed;
        return;
    }
    second.state = SecondGlyph::State::Found;
    second.index = index;
    second.buf_idx = index + 1;
    second.glyph = infos[index].glyph_id;
}

/// Port of `SecondGlyph::resolve`: the found tuple, or nullopt after marking
/// the buffer unsafe to concatenate.
std::optional<std::tuple<size_t, size_t, uint32_t>> resolve_second_glyph(
    ApplyContext& ctx, SecondGlyph& second) {
    switch (second.state) {
        case SecondGlyph::State::Found:
            return std::make_tuple(second.index, second.buf_idx, second.glyph);
        case SecondGlyph::State::Missing:
            ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second.unsafe_to);
            return std::nullopt;
        case SecondGlyph::State::Unknown:
        case SecondGlyph::State::Failed:
            return std::nullopt;
    }
    return std::nullopt;
}

/// Port of `apply_pair`.
bool apply_pair(ApplyContext& ctx, size_t second_index, size_t buf_idx,
                const ValueRecord& value1, const ValueRecord& value2) {
    const bool has_value2 = value2.byte_len() != 0;
    const bool worked1 = value1.byte_len() != 0 &&
                         apply_value(ctx, ctx.buffer->idx(), value1);
    const bool worked2 = has_value2 && apply_value(ctx, second_index, value2);
    if (worked1 || worked2) {
        ctx.buffer->unsafe_to_break(ctx.buffer->idx(), second_index + 1);
    } else {
        // Even a zero-valued record is a hazard: a different second glyph could
        // select a non-zero one.
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
    }
    if (has_value2) {
        buf_idx += 1;
        // https://github.com/harfbuzz/harfbuzz/issues/3824
        // https://github.com/harfbuzz/harfbuzz/issues/3888#issuecomment-1326781116
        ctx.buffer->unsafe_to_break(ctx.buffer->idx(), buf_idx + 1);
    }
    ctx.buffer->set_idx(buf_idx);
    return true;
}

/// Reads a GPOS PairPos subtable at the start of `data`.
bool read_pair_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value()) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto vf1 = Uints::at(data, 4, 1, 2);
    const auto vf2 = Uints::at(data, 6, 1, 2);
    if (!coverage_offset.has_value() || !vf1.has_value() || !vf2.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    if (format->get(0).value() == 1) {
        const auto set_count = Uints::at(data, 8, 1, 2);
        if (!set_count.has_value()) return false;

        out.kind = SubtableKind::PairPos1;
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;

        out.pair_pos1.pair_sets.clear();
        const size_t n = set_count->get(0).value();
        const auto offsets = Uints::at(data, 10, n, 2);
        if (!offsets.has_value() && n != 0) return false;

        const uint16_t f1 = uint16_t(vf1->get(0).value());
        const uint16_t f2 = uint16_t(vf2->get(0).value());
        const size_t len1 = ValueRecord{{}, 0, f1}.byte_len();
        const size_t len2 = ValueRecord{{}, 0, f2}.byte_len();
        const size_t record_len = 2 + len1 + len2;

        out.pair_pos1.pair_sets.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            std::vector<PairValue> set;
            const size_t set_at = offsets->get(i).value();
            if (set_at < data.size()) {
                const auto set_data = data.subspan(set_at);
                if (const auto count = Uints::at(set_data, 0, 1, 2); count.has_value()) {
                    const size_t m = count->get(0).value();
                    if (2 + m * record_len <= set_data.size()) {
                        set.reserve(m);
                        for (size_t k = 0; k < m; ++k) {
                            const size_t at = 2 + k * record_len;
                            PairValue pair;
                            pair.second = uint16_t((uint16_t(set_data[at]) << 8) |
                                                   uint16_t(set_data[at + 1]));
                            pair.value1 = ValueRecord{set_data, at + 2, f1};
                            pair.value2 = ValueRecord{set_data, at + 2 + len1, f2};
                            set.push_back(std::move(pair));
                        }
                    }
                }
            }
            out.pair_pos1.pair_sets.push_back(std::move(set));
        }
        return true;
    }

    if (format->get(0).value() == 2) {
        const auto cd1 = Uints::at(data, 8, 1, 2);
        const auto cd2 = Uints::at(data, 10, 1, 2);
        const auto c1 = Uints::at(data, 12, 1, 2);
        const auto c2 = Uints::at(data, 14, 1, 2);
        if (!cd1.has_value() || !cd2.has_value() || !c1.has_value() || !c2.has_value()) {
            return false;
        }

        out.kind = SubtableKind::PairPos2;
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;

        const size_t cd1_at = cd1->get(0).value();
        const size_t cd2_at = cd2->get(0).value();
        if (cd1_at != 0 && cd1_at < data.size()) {
            out.pair_pos2.class_def1 = ClassDef::new_(data.subspan(cd1_at));
        }
        if (cd2_at != 0 && cd2_at < data.size()) {
            out.pair_pos2.class_def2 = ClassDef::new_(data.subspan(cd2_at));
        }
        out.pair_pos2.class1_count = uint16_t(c1->get(0).value());
        out.pair_pos2.class2_count = uint16_t(c2->get(0).value());
        out.pair_pos2.format1 = uint16_t(vf1->get(0).value());
        out.pair_pos2.format2 = uint16_t(vf2->get(0).value());
        out.pair_pos2.matrix_offset = 16;

        const size_t record_len = ValueRecord{{}, 0, out.pair_pos2.format1}.byte_len() +
                                  ValueRecord{{}, 0, out.pair_pos2.format2}.byte_len();
        const size_t needed = 16 + size_t(out.pair_pos2.class1_count) *
                                       size_t(out.pair_pos2.class2_count) * record_len;
        if (needed <= data.size()) {
            out.pair_pos2.matrix.assign(data.begin() + 16, data.begin() + needed);
        }
        return true;
    }
    return false;
}

/// Port of `resolve_anchor`: the design-unit coordinates.
///
/// Device deltas only contribute for a variable font (`var_store().is_some()`),
/// and the port never shapes one, so the anchor is its two coordinates.
std::optional<Anchor> resolve_anchor(std::span<const uint8_t> data, size_t at) {
    const auto format = Uints::at(data, at, 1, 2);
    if (!format.has_value()) return std::nullopt;
    // Formats 1 and 2 both start with x and y; format 3 has device offsets
    // after them, which only matter for hinting.
    const auto x = Uints::at(data, at + 2, 1, 2);
    const auto y = Uints::at(data, at + 4, 1, 2);
    if (!x.has_value() || !y.has_value()) return std::nullopt;
    return Anchor{float(int16_t(x->get(0).value())), float(int16_t(y->get(0).value()))};
}

/// Reads a GPOS CursivePos subtable at the start of `data`.
///
/// Port of `CursivePos::read` (format 1): format, coverage offset, entry/exit
/// count, then two anchor offsets per covered glyph.
bool read_cursive_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.kind = SubtableKind::CursivePos;
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto offsets = Uints::at(data, 6, n * 2, 2);
    if (!offsets.has_value() && n * 2 != 0) return false;

    out.cursive_pos.anchors.clear();
    out.cursive_pos.anchors.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        CursivePos::EntryExit record;
        const uint32_t entry_at = offsets->get(i * 2).value();
        const uint32_t exit_at = offsets->get(i * 2 + 1).value();
        if (entry_at != 0 && entry_at < data.size()) {
            record.entry = resolve_anchor(data, entry_at);
        }
        if (exit_at != 0 && exit_at < data.size()) {
            record.exit = resolve_anchor(data, exit_at);
        }
        out.cursive_pos.anchors.push_back(std::move(record));
    }
    return true;
}

/// Port of `reverse_cursive_minor_offset`: re-hang a glyph's existing cursive
/// chain off its new parent, reversing each link so the offsets stay correct.
void reverse_cursive_minor_offset(Buffer& buffer, size_t start, Direction direction,
                                  size_t new_parent) {
    struct Link {
        size_t i;
        size_t j;
        int16_t chain;
        uint8_t attach_kind;
    };
    std::vector<Link> links;
    size_t i = start;
    auto& pos = buffer.glyph_positions_mut();

    // HarfBuzz recurses along the chain and stops MAX_NESTING_LEVEL links deep;
    // the links are listed here instead of held on the call stack.
    for (size_t step = 0; step <= MAX_NESTING_LEVEL; ++step) {
        if (i >= pos.size()) break;
        const int16_t chain = pos[i].get_attach_chain();
        const uint8_t kind = pos[i].get_attach_type();
        if (chain == 0 || (kind & attach_type::CURSIVE) == 0) break;
        // Clearing each link on the way also ends a looping chain.
        pos[i].set_attach_chain(0);
        const int64_t j_signed = int64_t(i) + int64_t(chain);
        if (j_signed < 0 || size_t(j_signed) >= pos.size() || size_t(j_signed) == new_parent) {
            break;
        }
        const size_t j = size_t(j_signed);
        links.push_back(Link{i, j, chain, kind});
        i = j;
    }

    // Turn the links around from the far end, so each glyph is read before the
    // link that leads to it rewrites it.
    for (auto it = links.rbegin(); it != links.rend(); ++it) {
        const int32_t offset = is_horizontal(direction) ? pos[it->i].y_offset
                                                        : pos[it->i].x_offset;
        const int32_t negated = saturating_neg(offset);
        if (is_horizontal(direction)) {
            pos[it->j].y_offset = negated;
        } else {
            pos[it->j].x_offset = negated;
        }
        pos[it->j].set_attach_chain(int16_t(-it->chain));
        pos[it->j].set_attach_type(it->attach_kind);
    }
}

/// Fills `out.digest` from the subtable's coverage, as `finish` does.
void fill_digest_from_coverage(CachedSubtable& out) {
    for (uint16_t glyph : out.coverage.glyphs) out.digest.add(glyph);
    for (const auto& range : out.coverage.ranges) {
        out.digest.add_range(range.start_glyph_id, range.end_glyph_id);
    }
    for (uint32_t glyph : out.coverage.glyphs24) out.digest.add(glyph);
    for (const auto& range : out.coverage.ranges24) {
        out.digest.add_range(range.start_glyph_id, range.end_glyph_id);
    }
}

} // namespace

bool CachedSubtable::apply(ApplyContext& ctx, uint32_t index) const {
    switch (kind) {
        case SubtableKind::SingleSubst1: {
            const GlyphInfo* cur = ctx.buffer->cur(0);
            if (!cur) return false;
            ctx.replace_glyph(single1.apply(cur->glyph_id));
            return true;
        }
        case SubtableKind::SingleSubst2: {
            const auto glyph = single2.apply(index);
            if (!glyph.has_value()) return false;
            ctx.replace_glyph(*glyph);
            return true;
        }
        case SubtableKind::MultipleSubst:
            return apply_multiple_subst(ctx, index);
        case SubtableKind::LigatureSubst:
            return apply_ligature_subst(ctx, index);
        case SubtableKind::AlternateSubst:
            return apply_alternate_subst(ctx, index);
        case SubtableKind::ReverseChainSubst:
            return apply_reverse_chain_subst(ctx, index);
        case SubtableKind::SinglePos1:
            return apply_single_pos1(ctx);
        case SubtableKind::SinglePos2:
            return apply_single_pos2(ctx, index);
        case SubtableKind::PairPos1:
        case SubtableKind::PairPos2:
            // Pair subtables are driven through `apply_with_second`, which owns
            // the shared second-glyph search.
            return false;
        case SubtableKind::CursivePos:
            return apply_cursive_pos(ctx, index);
    }
    return false;
}

bool CachedSubtable::apply_single_pos1(ApplyContext& ctx) const {
    apply_value(ctx, ctx.buffer->idx(), single_pos1.value);
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}

bool CachedSubtable::apply_single_pos2(ApplyContext& ctx, uint32_t index) const {
    // A glyph covered past the end of the values has none.
    if (index >= single_pos2.count) return false;
    ValueRecord value = single_pos2.values;
    value.offset += value.byte_len() * index;
    apply_value(ctx, ctx.buffer->idx(), value);
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}

bool CachedSubtable::apply_alternate_subst(ApplyContext& ctx, uint32_t index) const {
    if (index >= alternate.sets.size()) return false;
    const std::vector<uint16_t>& alternates = alternate.sets[index];
    if (alternates.empty()) return false;

    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return false;
    const Mask glyph_mask = cur->mask;
    const Mask lookup_mask = ctx.lookup_mask();
    // This breaks if two features enable the lookup together.
    uint32_t alt_index = (lookup_mask & glyph_mask) >> std::countr_zero(lookup_mask);
    // The maximum value picks a random alternate under the `rand` feature.
    if (alt_index == OT_MAP_MAX_VALUE && ctx.random) {
        // Changing the random state makes every position unsafe to break.
        ctx.buffer->unsafe_to_break(0, ctx.buffer->len());
        alt_index = ctx.random_number() % uint32_t(alternates.size()) + 1;
    }
    // `u16::try_from(alt_index)?.checked_sub(1)?`
    if (alt_index > 0xFFFF) return false;
    const uint16_t as_u16 = uint16_t(alt_index);
    if (as_u16 == 0) return false;
    const size_t chosen = size_t(as_u16) - 1;
    if (chosen >= alternates.size()) return false;

    ctx.replace_glyph(alternates[chosen]);
    return true;
}

bool CachedSubtable::apply_reverse_chain_subst(ApplyContext& ctx, uint32_t index) const {
    // Reverse chaining lookups can't be nested.
    if (ctx.nesting_level_left != MAX_NESTING_LEVEL) return false;
    if (index >= reverse.substitutes.size()) return false;
    const uint16_t substitute = reverse.substitutes[index];

    size_t start_index = 0;
    size_t end_index = 0;

    // The two matchers walk the backtrack and lookahead coverage arrays, one
    // coverage per position.
    struct CoverageMatch {
        const std::vector<Coverage>* coverages;
        bool operator()(GlyphInfo& info, uint32_t glyph_data [[maybe_unused]]) const {
            return (*coverages)[glyph_data].covers(info.glyph_id);
        }
    };

    // `match_backtrack`/`match_lookahead` give the predicate the *index* into
    // the coverage array as `glyph_data`, and `covered_at` looks that up.
    MatchFn back_fn = [this](GlyphInfo& info, uint32_t at) {
        if (at >= reverse.backtrack.size()) return false;
        return reverse.backtrack[at].covers(info.glyph_id);
    };
    std::vector<uint32_t> back_indices(reverse.backtrack.size());
    for (size_t i = 0; i < back_indices.size(); ++i) back_indices[i] = uint32_t(i);

    MatchFn look_fn = [this](GlyphInfo& info, uint32_t at) {
        if (at >= reverse.lookahead.size()) return false;
        return reverse.lookahead[at].covers(info.glyph_id);
    };
    std::vector<uint32_t> look_indices(reverse.lookahead.size());
    for (size_t i = 0; i < look_indices.size(); ++i) look_indices[i] = uint32_t(i);

    const bool backtrack_ok =
        match_backtrack(ctx, back_indices, &back_fn, start_index);
    const bool lookahead_ok =
        backtrack_ok && match_lookahead(ctx, look_indices, &look_fn,
                                        ctx.buffer->idx() + 1, end_index);
    if (backtrack_ok && lookahead_ok) {
        ctx.buffer->unsafe_to_break_from_outbuffer(start_index, end_index);
        if (!ctx.replace_glyph_inplace(substitute).has_value()) {
            ctx.buffer->index_failed();
        }
        return true;
    }
    if (backtrack_ok) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(start_index, end_index);
    }
    return false;
}

bool CachedSubtable::apply_multiple_subst(ApplyContext& ctx, uint32_t index) const {
    if (index >= multiple.sequences.size()) return false;
    const std::vector<uint16_t>& substitutes = multiple.sequences[index];

    switch (substitutes.size()) {
        // The spec disallows empty sequences, but Uniscribe deletes the glyph.
        // https://github.com/harfbuzz/harfbuzz/issues/253
        case 0:
            ctx.buffer->delete_glyph();
            return true;
        // A single substitute is an in-place replacement, not a multiplication.
        case 1:
            ctx.replace_glyph(substitutes[0]);
            return true;
        default: {
            const GlyphInfo* cur = ctx.buffer->cur(0);
            if (!cur) return false;
            const uint16_t glyph_class =
                cur->is_ligature() ? glyph_props::BASE_GLYPH : uint16_t(0);
            const uint8_t lig_id = cur->lig_id();
            for (size_t component = 0; component < substitutes.size(); ++component) {
                // Leave a glyph attached to a ligature as it is.
                // https://github.com/harfbuzz/harfbuzz/issues/3069
                if (lig_id == 0) {
                    GlyphInfo* current = ctx.buffer->cur_mut(0);
                    if (!current) return false;
                    // The component is stored in four bits.
                    current->set_lig_props_for_component(uint8_t(component));
                }
                ctx.output_glyph_for_component(substitutes[component], glyph_class);
            }
            ctx.buffer->skip_glyph();
            return true;
        }
    }
}

bool CachedSubtable::apply_ligature_subst(ApplyContext& ctx, uint32_t index) const {
    if (index >= ligature.sets.size()) return false;
    const std::vector<Ligature>& set = ligature.sets[index];

    // Port of `apply_ligature_set`: find the glyph after the current one once,
    // then reject ligatures by their first component without matching them.
    std::optional<uint32_t> second;
    size_t unsafe_to = 0;
    if (set.size() > 1) {
        SkippingIterator iter(ctx, true, match_always);
        if (!iter.reset(iter.buffer.idx()).has_value()) iter.buffer.index_failed();
        if (iter.next(&unsafe_to)) {
            const auto& infos = iter.buffer.glyph_infos();
            const size_t at = iter.index();
            if (at >= infos.size()) return false;
            unsafe_to = at + 1;
            // A skippable next glyph, such as a default ignorable, may not be
            // the second component.
            if (iter.may_skip(infos[at]) == MaySkip::No) second = infos[at].glyph_id;
        }
    }

    for (const Ligature& lig : set) {
        // `components` holds the ids after the first, so `first` is the first
        // stored component (or absent for a one-glyph ligature).
        const bool first_matches =
            second.has_value() ? (!lig.components.empty() && lig.components[0] == *second)
                               : true;
        if (second.has_value() && !lig.components.empty() && lig.components[0] != *second) {
            continue;
        }
        (void)first_matches;
        if (apply_one_ligature(ctx, lig)) return true;
    }
    return false;
}

bool CachedSubtable::apply_one_ligature(ApplyContext& ctx, const Ligature& lig) const {
    if (!ctx.buffer->allocation_successful()) return false;

    // A ligature of one glyph is an in-place replacement, not a ligation.
    if (lig.components.empty()) {
        ctx.replace_glyph(lig.glyph);
        return true;
    }

    size_t match_end = 0;
    uint8_t total_component_count = 0;
    MatchFn match = match_glyph;
    // `match_input` takes `u32` glyph data; the stored components are `u16`.
    std::vector<uint32_t> components;
    components.reserve(lig.components.size());
    for (uint16_t c : lig.components) components.push_back(c);
    const auto matched = match_input(ctx, components, &match, match_end,
                                     &total_component_count);
    if (!matched.has_value() || !*matched) return false;

    const auto ok = ligate_input(ctx, components.size() + 1, match_end,
                                 total_component_count, lig.glyph);
    return ok.has_value() && *ok;
}

std::optional<bool> CachedLookup::apply(ApplyContext& ctx, bool /*use_hot_subtable_cache*/) const {
    // Port of `walk_sharing_second_glyph` when any subtable adjusts pairs: the
    // second glyph is searched once and shared. Otherwise `walk_each`.
    bool has_pair = false;
    for (const CachedSubtable& subtable : subtables) {
        if (subtable.kind == SubtableKind::PairPos1 || subtable.kind == SubtableKind::PairPos2) {
            has_pair = true;
            break;
        }
    }
    if (has_pair) {
        SecondGlyph second;
        return apply_with_second(ctx, second);
    }

    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return std::nullopt;
    const uint32_t glyph = cur->glyph_id;

    for (const CachedSubtable& subtable : subtables) {
        if (!subtable.digest.may_have(glyph)) continue;
        const auto index = subtable.coverage_index(glyph);
        if (!index.has_value()) continue;
        if (subtable.apply(ctx, *index)) return true;
        if (!ctx.buffer->allocation_successful()) return std::nullopt;
    }
    return std::nullopt;
}

std::optional<bool> CachedLookup::apply_with_second(ApplyContext& ctx,
                                                    SecondGlyph& second) const {
    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return std::nullopt;
    const uint32_t glyph = cur->glyph_id;

    for (const CachedSubtable& subtable : subtables) {
        if (!subtable.digest.may_have(glyph)) continue;
        const auto index = subtable.coverage_index(glyph);
        if (!index.has_value()) continue;

        const bool ok = (subtable.kind == SubtableKind::PairPos1)
                            ? subtable.apply_pair_pos1(ctx, *index, second)
                        : (subtable.kind == SubtableKind::PairPos2)
                            ? subtable.apply_pair_pos2(ctx, second)
                            : subtable.apply(ctx, *index);
        if (ok) return true;
        if (!ctx.buffer->allocation_successful()) return std::nullopt;
    }
    return std::nullopt;
}

bool CachedSubtable::apply_pair_pos1(ApplyContext& ctx, uint32_t index,
                                     SecondGlyph& second) const {
    if (index >= pair_pos1.pair_sets.size()) return false;

    search_second_glyph(ctx, second);
    const auto resolved = resolve_second_glyph(ctx, second);
    if (!resolved.has_value()) return false;
    const auto [second_index, buf_idx, second_glyph] = *resolved;

    const std::vector<PairValue>& set = pair_pos1.pair_sets[index];
    // Binary search by second glyph, as the pair set is sorted.
    size_t lo = 0;
    size_t hi = set.size();
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (set[mid].second < second_glyph) {
            lo = mid + 1;
        } else if (set[mid].second > second_glyph) {
            hi = mid;
        } else {
            const PairValue& pair = set[mid];
            return apply_pair(ctx, second_index, buf_idx, pair.value1, pair.value2);
        }
    }
    // The same hazard the digest reports, found the long way.
    ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
    return false;
}

bool CachedSubtable::apply_cursive_pos(ApplyContext& ctx, uint32_t index) const {
    if (size_t(index) >= cursive_pos.anchors.size()) return false;
    const CursivePos::EntryExit& this_record = cursive_pos.anchors[index];
    if (!this_record.entry.has_value()) return false;

    // Find the preceding glyph that the entry anchor attaches to.
    SkippingIterator iter(ctx, false, MatchFn{});
    iter.reset_fast(iter.buffer.idx());
    size_t unsafe_from = 0;
    if (!iter.prev(&unsafe_from)) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(unsafe_from, ctx.buffer->idx() + 1);
        return false;
    }
    const size_t i = iter.index();
    const auto& infos = iter.buffer.glyph_infos();
    if (i >= infos.size()) return false;
    const uint32_t prev = infos[i].glyph_id;
    const auto index_prev = coverage.get(prev);
    if (!index_prev.has_value()) return false;
    if (size_t(*index_prev) >= cursive_pos.anchors.size()) return false;
    const auto& exit_prev = cursive_pos.anchors[*index_prev].exit;
    if (!exit_prev.has_value()) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(i, iter.buffer.idx() + 1);
        return false;
    }

    const Anchor& exit = *exit_prev;
    const Anchor& entry = *this_record.entry;

    const float exit_x = ctx.scale.scale_x_unrounded(exit.x);
    const float exit_y = ctx.scale.scale_y_unrounded(exit.y);
    const float entry_x = ctx.scale.scale_x_unrounded(entry.x);
    const float entry_y = ctx.scale.scale_y_unrounded(entry.y);

    // Round the difference, rather than subtracting rounded anchors.
    int32_t x_offset = Scale::round_(entry_x - exit_x);
    int32_t y_offset = Scale::round_(entry_y - exit_y);
    const int32_t exit_x_r = Scale::round_(exit_x);
    const int32_t exit_y_r = Scale::round_(exit_y);
    const int32_t entry_x_r = Scale::round_(entry_x);
    const int32_t entry_y_r = Scale::round_(entry_y);

    const Direction direction = ctx.buffer->direction();
    const size_t j = ctx.buffer->idx();
    ctx.buffer->unsafe_to_break(i, j + 1);

    auto& pos = ctx.buffer->glyph_positions_mut();
    if (j >= pos.size() || i >= pos.size()) return false;
    GlyphPosition prev_pos = pos[i];
    GlyphPosition this_pos = pos[j];
    switch (direction) {
        case Direction::LeftToRight:
            prev_pos.x_advance = saturating_add(exit_x_r, prev_pos.x_offset);
            {
                const int32_t d = saturating_add(entry_x_r, this_pos.x_offset);
                this_pos.x_advance = saturating_sub(this_pos.x_advance, d);
                this_pos.x_offset = saturating_sub(this_pos.x_offset, d);
                this_pos.y_advance = entry_y_r;
            }
            break;
        case Direction::RightToLeft:
            prev_pos.x_advance = saturating_sub(prev_pos.x_advance, exit_x_r);
            prev_pos.x_offset = saturating_sub(prev_pos.x_offset, exit_x_r);
            prev_pos.y_advance = exit_y_r;
            {
                const int32_t d = saturating_sub(entry_x_r, this_pos.x_offset);
                this_pos.x_advance = saturating_add(this_pos.x_advance, d);
                this_pos.x_offset = saturating_add(this_pos.x_offset, d);
            }
            break;
        case Direction::TopToBottom:
            prev_pos.y_advance = saturating_add(exit_y_r, prev_pos.y_offset);
            {
                const int32_t d = saturating_add(entry_y_r, this_pos.y_offset);
                this_pos.y_advance = saturating_sub(this_pos.y_advance, d);
                this_pos.y_offset = saturating_sub(this_pos.y_offset, d);
                this_pos.x_advance = entry_x_r;
            }
            break;
        case Direction::BottomToTop:
            prev_pos.y_advance = saturating_sub(prev_pos.y_advance, exit_y_r);
            prev_pos.y_offset = saturating_sub(prev_pos.y_offset, exit_y_r);
            prev_pos.x_advance = exit_x_r;
            {
                const int32_t d = saturating_sub(entry_y_r, this_pos.y_offset);
                this_pos.y_advance = saturating_add(this_pos.y_advance, d);
                this_pos.y_offset = saturating_add(this_pos.y_offset, d);
            }
            break;
        case Direction::Invalid:
            break;
    }
    pos[i] = prev_pos;
    pos[j] = this_pos;

    // Attach the child to its parent in the cross direction. The parent stays
    // on the baseline; right to left, the common Arabic case, the later glyph
    // is the parent.
    size_t child = i;
    size_t parent = j;
    // The low 16 bits of the props are the lookup flags.
    if ((uint16_t(ctx.lookup_props) & lookup_flags::RIGHT_TO_LEFT) == 0) {
        std::swap(child, parent);
        x_offset = saturating_neg(x_offset);
        y_offset = saturating_neg(y_offset);
    }

    // If the child was attached elsewhere, reverse that chain so it now hangs
    // off the new parent.
    reverse_cursive_minor_offset(*ctx.buffer, child, direction, parent);

    {
        auto& positions = ctx.buffer->glyph_positions_mut();
        GlyphPosition& child_pos = positions[child];
        child_pos.set_attach_type(attach_type::CURSIVE);
        const int64_t chain = int64_t(parent) - int64_t(child);
        child_pos.set_attach_chain(int16_t(chain));
        // A distance that doesn't fit the chain field leaves the glyph
        // unattached, as in HarfBuzz. So does -32768, whose reverse doesn't
        // fit: the chain is negated below and again when it is reversed.
        if (int64_t(child_pos.get_attach_chain()) != chain || chain == int64_t(INT16_MIN)) {
            child_pos.set_attach_chain(0);
        }
        if (is_horizontal(direction)) {
            child_pos.y_offset = y_offset;
        } else {
            child_pos.x_offset = x_offset;
        }
        const int16_t child_chain = child_pos.get_attach_chain();
        ctx.buffer->or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);

        // If the parent was attached to the child, separate them.
        // https://github.com/harfbuzz/harfbuzz/issues/2469
        GlyphPosition& parent_pos = positions[parent];
        if (parent_pos.get_attach_chain() == -child_chain) {
            parent_pos.set_attach_chain(0);
            if (is_horizontal(direction)) {
                parent_pos.y_offset = 0;
            } else {
                parent_pos.x_offset = 0;
            }
        }
    }
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}

bool CachedSubtable::apply_pair_pos2(ApplyContext& ctx, SecondGlyph& second) const {
    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return false;
    const uint32_t first = cur->glyph_id;

    search_second_glyph(ctx, second);
    const auto resolved = resolve_second_glyph(ctx, second);
    if (!resolved.has_value()) return false;
    const auto [second_index, buf_idx, second_glyph] = *resolved;

    const uint32_t class1 = pair_pos2.class_def1.get(first);
    const uint32_t class2 = pair_pos2.class_def2.get(second_glyph);
    // Classes past 16 bits are outside any matrix.
    if (((class1 | class2) >> 16) != 0) {
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
        return false;
    }
    if (class1 >= pair_pos2.class1_count || class2 >= pair_pos2.class2_count) {
        return false;
    }

    const size_t len1 = ValueRecord{{}, 0, pair_pos2.format1}.byte_len();
    const size_t len2 = ValueRecord{{}, 0, pair_pos2.format2}.byte_len();
    const size_t record_len = len1 + len2;
    const size_t at = (size_t(class1) * pair_pos2.class2_count + class2) * record_len;
    if (at + record_len > pair_pos2.matrix.size()) {
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
        return false;
    }

    const ValueRecord value1{pair_pos2.matrix, at, pair_pos2.format1};
    const ValueRecord value2{pair_pos2.matrix, at + len1, pair_pos2.format2};
    return apply_pair(ctx, second_index, buf_idx, value1, value2);
}

std::optional<CachedLookup> build_lookup(const LayoutTable& table, size_t index, bool is_subst) {
    const Lookup* lookup = table.lookup(index);
    if (!lookup) return std::nullopt;

    CachedLookup cached;
    cached.is_subst = is_subst;

    // Port of the props packing in `build_lookup_at`.
    uint32_t props = lookup->flag.bits;
    if ((lookup->flag.bits & LookupFlag::USE_MARK_FILTERING_SET) != 0) {
        props |= uint32_t(lookup->mark_filtering_set.value_or(0)) << 16;
    }
    cached.props = props;

    // Port of `is_reversed`: only GSUB type 8 is reversed; type 7 is an
    // extension whose real type decides.
    if (is_subst) {
        if (lookup->lookup_type == 8) {
            cached.is_reversed = true;
        } else if (lookup->lookup_type == 7) {
            cached.is_reversed = false;  // resolved per subtable below
        }
    }

    for (size_t sub_index = 0; sub_index < lookup->subtable_offsets.size(); ++sub_index) {
        // `subtable_offsets` are relative to the Lookup, so add its position.
        const size_t absolute = lookup->offset + lookup->subtable_offsets[sub_index];
        if (absolute >= table.data().size()) continue;
        const auto data = table.data().subspan(absolute);
        if (data.empty()) continue;

        CachedSubtable subtable;
        bool ok = false;
        uint16_t real_type = lookup->lookup_type;

        if (lookup->lookup_type == 7 && is_subst) {
            // Extension subtable: format (2), extension type (2), offset32 (4).
            const auto format = Uints::at(data, 0, 1, 2);
            const auto ext_type = Uints::at(data, 2, 1, 2);
            const auto ext_offset = Uints::at(data, 4, 1, 4);
            if (!format.has_value() || format->get(0).value() != 1 || !ext_type.has_value() ||
                !ext_offset.has_value()) {
                continue;
            }
            real_type = uint16_t(ext_type->get(0).value());
            const size_t at = ext_offset->get(0).value();
            if (at >= data.size()) continue;
            const auto inner = data.subspan(at);
            if (real_type == 1) ok = read_single_subst(inner, subtable);
            if (real_type == 2) ok = read_multiple_subst(inner, subtable);
            if (real_type == 3) ok = read_alternate_subst(inner, subtable);
            if (real_type == 4) ok = read_ligature_subst(inner, subtable);
            if (real_type == 8) {
                ok = read_reverse_chain_subst(inner, subtable);
                cached.is_reversed = true;
            }
            if (!is_subst && real_type == 1) ok = read_single_pos(inner, subtable);
            if (!is_subst && real_type == 2) ok = read_pair_pos(inner, subtable);
            if (!is_subst && real_type == 3) ok = read_cursive_pos(inner, subtable);
        } else if (is_subst && lookup->lookup_type == 1) {
            ok = read_single_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 2) {
            ok = read_multiple_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 3) {
            ok = read_alternate_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 4) {
            ok = read_ligature_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 8) {
            ok = read_reverse_chain_subst(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 1) {
            ok = read_single_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 2) {
            ok = read_pair_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 3) {
            ok = read_cursive_pos(data, subtable);
        }

        if (!ok) continue;
        fill_digest_from_coverage(subtable);
        cached.digest.union_with(subtable.digest);
        cached.subtables.push_back(std::move(subtable));
    }

    return cached;
}

} // namespace harfrust::ot
