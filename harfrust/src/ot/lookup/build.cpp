// Port of harfrust-0.16.1/src/ot/lookup/build.rs: turning table bytes into the
// cached lookup shapes.
//
// Each `read_<kind>` below parses one subtable format into the plain structures
// of `lookup.hpp`; `build_lookup` then assembles a lookup from them and fills
// the digest `apply_forward` scans with.


#include <cstdio>
#include <cstdlib>

#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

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
            out.set_payload<SingleSubst1>(SubtableKind::SingleSubst1);
            out.payload_as<SingleSubst1>().delta = static_cast<int16_t>(delta->get(0).value());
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
            out.set_payload<SingleSubst2>(SubtableKind::SingleSubst2);
            out.coverage = Coverage::new_(data.subspan(cov_at));
            if (out.coverage.is_none()) return false;

            const size_t n = count->get(0).value();
            const auto subs = Uints::at(data, 6, n, 2);
            if (!subs.has_value()) return false;
            out.payload_as<SingleSubst2>().substitutes.clear();
            out.payload_as<SingleSubst2>().substitutes.reserve(n);
            for (size_t i = 0; i < n; ++i) {
                out.payload_as<SingleSubst2>().substitutes.push_back(uint16_t(subs->get(i).value()));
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

    out.set_payload<MultipleSubst>(SubtableKind::MultipleSubst);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto offsets = Uints::at(data, 6, n, 2);
    if (!offsets.has_value() && n != 0) return false;

    out.payload_as<MultipleSubst>().sequences.clear();
    out.payload_as<MultipleSubst>().sequences.reserve(n);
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
        out.payload_as<MultipleSubst>().sequences.push_back(std::move(sequence));
    }
    return true;
}

/// Reads a GSUB LigatureSubst subtable at the start of `data`.
///
/// Port of `gsub::LigatureSubst::read` (format 1) plus the set/ligature walk:
/// LigatureSet is a count and offsets to Ligature, Ligature is the resulting
/// glyph, a component count (the whole sequence) and the ids after the first.

bool read_ligature_subst(std::span<const uint8_t> data, CachedSubtable& out,
                         Budget& budget) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.set_payload<LigatureSubst>(SubtableKind::LigatureSubst);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    // Port of `charge_ligature_sets`: the set count, each set's length and each
    // ligature's size come out of the build allowance *before* the walk, so a
    // font cannot make this loop run unbounded.
    if (!budget.work(n)) return false;
    const auto set_offsets = Uints::at(data, 6, n, 2);
    if (!set_offsets.has_value() && n != 0) return false;

    out.payload_as<LigatureSubst>().sets.clear();
    out.payload_as<LigatureSubst>().sets.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t set_at = set_offsets->get(i).value();
        if (set_at >= data.size()) return false;
        const auto set_data = data.subspan(set_at);
        const auto lig_count = Uints::at(set_data, 0, 1, 2);
        if (!lig_count.has_value()) return false;
        const size_t m = lig_count->get(0).value();
        if (!budget.work(m)) return false;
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
        out.payload_as<LigatureSubst>().sets.push_back(std::move(set));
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

    out.set_payload<AlternateSubst>(SubtableKind::AlternateSubst);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto offsets = Uints::at(data, 6, n, 2);
    if (!offsets.has_value() && n != 0) return false;

    out.payload_as<AlternateSubst>().sets.clear();
    out.payload_as<AlternateSubst>().sets.reserve(n);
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
        out.payload_as<AlternateSubst>().sets.push_back(std::move(set));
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

    out.set_payload<ReverseChainSubst>(SubtableKind::ReverseChainSubst);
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

    out.payload_as<ReverseChainSubst>().substitutes.clear();
    out.payload_as<ReverseChainSubst>().substitutes.reserve(covered);
    for (size_t i = 0; i < covered; ++i) {
        out.payload_as<ReverseChainSubst>().substitutes.push_back(uint16_t(subs->get(i).value()));
    }
    (void)sub_n;

    out.payload_as<ReverseChainSubst>().backtrack.clear();
    out.payload_as<ReverseChainSubst>().backtrack.reserve(back_n);
    for (size_t i = 0; i < back_n; ++i) {
        const size_t at = back_offsets->get(i).value();
        if (at == 0 || at >= data.size()) return false;
        out.payload_as<ReverseChainSubst>().backtrack.push_back(Coverage::new_(data.subspan(at)));
    }
    out.payload_as<ReverseChainSubst>().lookahead.clear();
    out.payload_as<ReverseChainSubst>().lookahead.reserve(look_n);
    for (size_t i = 0; i < look_n; ++i) {
        const size_t at = look_offsets->get(i).value();
        if (at == 0 || at >= data.size()) return false;
        out.payload_as<ReverseChainSubst>().lookahead.push_back(Coverage::new_(data.subspan(at)));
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
        out.set_payload<SinglePos1>(SubtableKind::SinglePos1);
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;
        out.payload_as<SinglePos1>().value = ValueRecord{data, 6, vf};
        return true;
    }
    if (format->get(0).value() == 2) {
        const auto value_count = Uints::at(data, 6, 1, 2);
        if (!value_count.has_value()) return false;
        out.set_payload<SinglePos2>(SubtableKind::SinglePos2);
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;
        out.payload_as<SinglePos2>().values = ValueRecord{data, 8, vf};
        out.payload_as<SinglePos2>().count = value_count->get(0).value();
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

        out.set_payload<PairPos1>(SubtableKind::PairPos1);
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;

        out.payload_as<PairPos1>().pair_sets.clear();
        const size_t n = set_count->get(0).value();
        const auto offsets = Uints::at(data, 10, n, 2);
        if (!offsets.has_value() && n != 0) return false;

        const uint16_t f1 = uint16_t(vf1->get(0).value());
        const uint16_t f2 = uint16_t(vf2->get(0).value());
        const size_t len1 = ValueRecord{{}, 0, f1}.byte_len();
        const size_t len2 = ValueRecord{{}, 0, f2}.byte_len();
        const size_t record_len = 2 + len1 + len2;

        out.payload_as<PairPos1>().pair_sets.reserve(n);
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
            out.payload_as<PairPos1>().pair_sets.push_back(std::move(set));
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

        out.set_payload<PairPos2>(SubtableKind::PairPos2);
        out.coverage = Coverage::new_(data.subspan(cov_at));
        if (out.coverage.is_none()) return false;

        const size_t cd1_at = cd1->get(0).value();
        const size_t cd2_at = cd2->get(0).value();
        if (cd1_at != 0 && cd1_at < data.size()) {
            out.payload_as<PairPos2>().class_def1 = ClassDef::new_(data.subspan(cd1_at));
        }
        if (cd2_at != 0 && cd2_at < data.size()) {
            out.payload_as<PairPos2>().class_def2 = ClassDef::new_(data.subspan(cd2_at));
        }
        out.payload_as<PairPos2>().class1_count = uint16_t(c1->get(0).value());
        out.payload_as<PairPos2>().class2_count = uint16_t(c2->get(0).value());
        out.payload_as<PairPos2>().format1 = uint16_t(vf1->get(0).value());
        out.payload_as<PairPos2>().format2 = uint16_t(vf2->get(0).value());
        out.payload_as<PairPos2>().matrix_offset = 16;

        const size_t record_len = ValueRecord{{}, 0, out.payload_as<PairPos2>().format1}.byte_len() +
                                  ValueRecord{{}, 0, out.payload_as<PairPos2>().format2}.byte_len();
        const size_t needed = 16 + size_t(out.payload_as<PairPos2>().class1_count) *
                                       size_t(out.payload_as<PairPos2>().class2_count) * record_len;
        if (needed <= data.size()) {
            out.payload_as<PairPos2>().matrix.assign(data.begin() + 16, data.begin() + needed);
        }
        return true;
    }
    return false;
}

/// Port of `resolve_anchor`: the design-unit coordinates.
///
/// Device deltas only contribute for a variable font (`var_store().is_some()`),
/// and the port never shapes one, so the anchor is its two coordinates.

bool read_cursive_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !count.has_value()) return false;

    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.set_payload<CursivePos>(SubtableKind::CursivePos);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;

    const size_t n = count->get(0).value();
    const auto offsets = Uints::at(data, 6, n * 2, 2);
    if (!offsets.has_value() && n * 2 != 0) return false;

    out.payload_as<CursivePos>().anchors.clear();
    out.payload_as<CursivePos>().anchors.reserve(n);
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
        out.payload_as<CursivePos>().anchors.push_back(std::move(record));
    }
    return true;
}

/// Port of `reverse_cursive_minor_offset`: re-hang a glyph's existing cursive
/// chain off its new parent, reversing each link so the offsets stay correct.

bool read_mark_base_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto mark_cov = Uints::at(data, 2, 1, 2);
    const auto base_cov = Uints::at(data, 4, 1, 2);
    const auto class_count = Uints::at(data, 6, 1, 2);
    const auto mark_array = Uints::at(data, 8, 1, 2);
    const auto base_array = Uints::at(data, 10, 1, 2);
    if (!mark_cov.has_value() || !base_cov.has_value() || !class_count.has_value() ||
        !mark_array.has_value() || !base_array.has_value()) {
        return false;
    }

    const size_t mark_cov_at = mark_cov->get(0).value();
    const size_t base_cov_at = base_cov->get(0).value();
    const size_t marks_at = mark_array->get(0).value();
    const size_t bases_at = base_array->get(0).value();
    if (mark_cov_at >= data.size() || base_cov_at >= data.size() || marks_at >= data.size() ||
        bases_at >= data.size()) {
        return false;
    }

    out.set_payload<MarkBasePos>(SubtableKind::MarkBasePos);
    out.coverage = Coverage::new_(data.subspan(mark_cov_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<MarkBasePos>().base_coverage = Coverage::new_(data.subspan(base_cov_at));

    const auto marks_data = data.subspan(marks_at);
    if (const auto count = Uints::at(marks_data, 0, 1, 2); count.has_value()) {
        out.payload_as<MarkBasePos>().marks.data = marks_data;
        out.payload_as<MarkBasePos>().marks.count = count->get(0).value();
    }
    out.payload_as<MarkBasePos>().bases =
        anchor_rows_read(data.subspan(bases_at), 2, uint16_t(class_count->get(0).value()), 2);
    return true;
}

/// Reads a GPOS MarkLigPos subtable at the start of `data`.

bool read_mark_lig_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto mark_cov = Uints::at(data, 2, 1, 2);
    const auto lig_cov = Uints::at(data, 4, 1, 2);
    const auto class_count = Uints::at(data, 6, 1, 2);
    const auto mark_array = Uints::at(data, 8, 1, 2);
    const auto lig_array = Uints::at(data, 10, 1, 2);
    if (!mark_cov.has_value() || !lig_cov.has_value() || !class_count.has_value() ||
        !mark_array.has_value() || !lig_array.has_value()) {
        return false;
    }

    const size_t mark_cov_at = mark_cov->get(0).value();
    const size_t lig_cov_at = lig_cov->get(0).value();
    const size_t marks_at = mark_array->get(0).value();
    const size_t ligs_at = lig_array->get(0).value();
    if (mark_cov_at >= data.size() || lig_cov_at >= data.size() || marks_at >= data.size() ||
        ligs_at >= data.size()) {
        return false;
    }

    out.set_payload<MarkLigPos>(SubtableKind::MarkLigPos);
    out.coverage = Coverage::new_(data.subspan(mark_cov_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<MarkLigPos>().ligature_coverage = Coverage::new_(data.subspan(lig_cov_at));
    out.payload_as<MarkLigPos>().mark_class_count = uint16_t(class_count->get(0).value());

    const auto marks_data = data.subspan(marks_at);
    if (const auto count = Uints::at(marks_data, 0, 1, 2); count.has_value()) {
        out.payload_as<MarkLigPos>().marks.data = marks_data;
        out.payload_as<MarkLigPos>().marks.count = count->get(0).value();
    }
    out.payload_as<MarkLigPos>().ligature_data = data.subspan(ligs_at);
    out.payload_as<MarkLigPos>().ligature_offsets_at = 2;
    return true;
}

/// Reads a GPOS MarkMarkPos subtable at the start of `data`.

bool read_mark_mark_pos(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;

    const auto mark1_cov = Uints::at(data, 2, 1, 2);
    const auto mark2_cov = Uints::at(data, 4, 1, 2);
    const auto class_count = Uints::at(data, 6, 1, 2);
    const auto mark1_array = Uints::at(data, 8, 1, 2);
    const auto mark2_array = Uints::at(data, 10, 1, 2);
    if (!mark1_cov.has_value() || !mark2_cov.has_value() || !class_count.has_value() ||
        !mark1_array.has_value() || !mark2_array.has_value()) {
        return false;
    }

    const size_t m1_at = mark1_cov->get(0).value();
    const size_t m2_at = mark2_cov->get(0).value();
    const size_t arr1_at = mark1_array->get(0).value();
    const size_t arr2_at = mark2_array->get(0).value();
    if (m1_at >= data.size() || m2_at >= data.size() || arr1_at >= data.size() ||
        arr2_at >= data.size()) {
        return false;
    }

    out.set_payload<MarkMarkPos>(SubtableKind::MarkMarkPos);
    out.coverage = Coverage::new_(data.subspan(m1_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<MarkMarkPos>().mark2_coverage = Coverage::new_(data.subspan(m2_at));

    const auto marks1_data = data.subspan(arr1_at);
    if (const auto count = Uints::at(marks1_data, 0, 1, 2); count.has_value()) {
        out.payload_as<MarkMarkPos>().marks1.data = marks1_data;
        out.payload_as<MarkMarkPos>().marks1.count = count->get(0).value();
    }
    out.payload_as<MarkMarkPos>().marks2 =
        anchor_rows_read(data.subspan(arr2_at), 2, uint16_t(class_count->get(0).value()), 2);
    return true;
}

/// Ports of `ParsedRule::try_plain` / `try_chain`.
///
/// Reads one context rule at `data`; `width` is the size of a value (2 for the
/// original formats, 3 for the extended ones).

bool read_sequence_context_1(std::span<const uint8_t> data, CachedSubtable& out,
                            Budget& budget) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;
    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto set_count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !set_count.has_value()) return false;
    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.set_payload<ChainContextRules>(SubtableKind::ChainContextRules);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<ChainContextRules>().layout = RuleLayout{false, 2};
    out.payload_as<ChainContextRules>().uses_classes = false;
    read_rule_sets(data, set_count->get(0).value(), out.payload_as<ChainContextRules>().layout, 2, 6,
                   out.payload_as<ChainContextRules>().rule_sets, budget);
    return true;
}

/// Port of `ChainContext1` for a *chained* sequence context: format 1.

bool read_chained_sequence_context_1(std::span<const uint8_t> data, CachedSubtable& out,
                                    Budget& budget) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 1) return false;
    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto set_count = Uints::at(data, 4, 1, 2);
    if (!coverage_offset.has_value() || !set_count.has_value()) return false;
    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.set_payload<ChainContextRules>(SubtableKind::ChainContextRules);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<ChainContextRules>().layout = RuleLayout{true, 2};
    out.payload_as<ChainContextRules>().uses_classes = false;
    read_rule_sets(data, set_count->get(0).value(), out.payload_as<ChainContextRules>().layout, 2, 6,
                   out.payload_as<ChainContextRules>().rule_sets, budget);
    return true;
}

/// Port of `ChainContext2` for a *plain* class sequence context: format 2.

bool read_sequence_context_2(std::span<const uint8_t> data, CachedSubtable& out,
                            Budget& budget) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 2) return false;
    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto class_def_offset = Uints::at(data, 4, 1, 2);
    const auto set_count = Uints::at(data, 6, 1, 2);
    if (!coverage_offset.has_value() || !class_def_offset.has_value() ||
        !set_count.has_value()) {
        return false;
    }
    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.set_payload<ChainContextRules>(SubtableKind::ChainContextRules);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<ChainContextRules>().layout = RuleLayout{false, 2};
    out.payload_as<ChainContextRules>().uses_classes = true;
    if (const size_t cd_at = class_def_offset->get(0).value(); cd_at != 0 && cd_at < data.size()) {
        out.payload_as<ChainContextRules>().input_class = ClassDef::new_(data.subspan(cd_at));
    }
    read_rule_sets(data, set_count->get(0).value(), out.payload_as<ChainContextRules>().layout, 2, 8,
                   out.payload_as<ChainContextRules>().rule_sets, budget);
    return true;
}

/// Port of `ChainContext2` for a *chained* class sequence context: format 2.

bool read_chained_sequence_context_2(std::span<const uint8_t> data, CachedSubtable& out,
                                    Budget& budget) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 2) return false;
    const auto coverage_offset = Uints::at(data, 2, 1, 2);
    const auto backtrack_cd = Uints::at(data, 4, 1, 2);
    const auto input_cd = Uints::at(data, 6, 1, 2);
    const auto lookahead_cd = Uints::at(data, 8, 1, 2);
    const auto set_count = Uints::at(data, 10, 1, 2);
    if (!coverage_offset.has_value() || !backtrack_cd.has_value() || !input_cd.has_value() ||
        !lookahead_cd.has_value() || !set_count.has_value()) {
        return false;
    }
    const size_t cov_at = coverage_offset->get(0).value();
    if (cov_at >= data.size()) return false;

    out.set_payload<ChainContextRules>(SubtableKind::ChainContextRules);
    out.coverage = Coverage::new_(data.subspan(cov_at));
    if (out.coverage.is_none()) return false;
    out.payload_as<ChainContextRules>().layout = RuleLayout{true, 2};
    out.payload_as<ChainContextRules>().uses_classes = true;
    if (const size_t at = backtrack_cd->get(0).value(); at != 0 && at < data.size()) {
        out.payload_as<ChainContextRules>().backtrack_class = ClassDef::new_(data.subspan(at));
    }
    if (const size_t at = input_cd->get(0).value(); at != 0 && at < data.size()) {
        out.payload_as<ChainContextRules>().input_class = ClassDef::new_(data.subspan(at));
    }
    if (const size_t at = lookahead_cd->get(0).value(); at != 0 && at < data.size()) {
        out.payload_as<ChainContextRules>().lookahead_class = ClassDef::new_(data.subspan(at));
    }
    read_rule_sets(data, set_count->get(0).value(), out.payload_as<ChainContextRules>().layout, 2, 12,
                   out.payload_as<ChainContextRules>().rule_sets, budget);
    return true;
}

/// Port of `ChainContext3` for a *plain* context, format 3: coverage based.

bool read_sequence_context_3(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 3) return false;
    const auto glyph_count = Uints::at(data, 2, 1, 2);
    const auto record_count = Uints::at(data, 4, 1, 2);
    if (!glyph_count.has_value() || !record_count.has_value()) return false;

    out.set_payload<ChainContextCoverage>(SubtableKind::ChainContextCoverage);
    out.payload_as<ChainContextCoverage>().chained = false;
    auto coverages = read_coverage_list(data, 2);
    // The first coverage is the subtable's own; the rest are the inputs after it.
    if (coverages.empty()) return false;
    out.coverage = coverages.front();
    out.payload_as<ChainContextCoverage>().inputs.assign(coverages.begin() + 1, coverages.end());

    const size_t gc = glyph_count->get(0).value();
    const size_t rc = record_count->get(0).value();
    const size_t records_at = 6 + gc * 2;
    out.payload_as<ChainContextCoverage>().records.clear();
    for (size_t i = 0; i < rc; ++i) {
        const auto rec = Uints::at(data, records_at + i * 4, 2, 2);
        if (!rec.has_value()) break;
        SequenceLookupRecord record;
        record.sequence_index = uint16_t(rec->get(0).value());
        record.lookup_list_index = uint16_t(rec->get(1).value());
        out.payload_as<ChainContextCoverage>().records.push_back(record);
    }
    return true;
}

/// Port of `ChainContext3` for a *chained* context, format 3.

bool read_chained_sequence_context_3(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value() || format->get(0).value() != 3) return false;

    // format, backtrack count+coverages, input count+coverages,
    // lookahead count+coverages, record count, records.
    size_t at = 2;
    auto count_at = [&](size_t where) { return Uints::at(data, where, 1, 2); };

    const auto backtrack_count = count_at(at);
    if (!backtrack_count.has_value()) return false;
    const size_t bc = backtrack_count->get(0).value();
    auto backtrack = read_coverage_list(data, at);
    at += 2 + bc * 2;

    const auto input_count = count_at(at);
    if (!input_count.has_value()) return false;
    const size_t ic = input_count->get(0).value();
    auto inputs = read_coverage_list(data, at);
    at += 2 + ic * 2;

    const auto lookahead_count = count_at(at);
    if (!lookahead_count.has_value()) return false;
    const size_t lc = lookahead_count->get(0).value();
    auto lookahead = read_coverage_list(data, at);
    at += 2 + lc * 2;

    const auto record_count = count_at(at);
    if (!record_count.has_value()) return false;
    const size_t rc = record_count->get(0).value();
    at += 2;

    out.set_payload<ChainContextCoverage>(SubtableKind::ChainContextCoverage);
    out.payload_as<ChainContextCoverage>().chained = true;
    out.payload_as<ChainContextCoverage>().backtrack = std::move(backtrack);
    out.payload_as<ChainContextCoverage>().lookahead = std::move(lookahead);
    if (inputs.empty()) return false;
    out.coverage = inputs.front();
    out.payload_as<ChainContextCoverage>().inputs.assign(inputs.begin() + 1, inputs.end());

    out.payload_as<ChainContextCoverage>().records.clear();
    for (size_t i = 0; i < rc; ++i) {
        const auto rec = Uints::at(data, at + i * 4, 2, 2);
        if (!rec.has_value()) break;
        SequenceLookupRecord record;
        record.sequence_index = uint16_t(rec->get(0).value());
        record.lookup_list_index = uint16_t(rec->get(1).value());
        out.payload_as<ChainContextCoverage>().records.push_back(record);
    }
    return true;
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



std::optional<CachedLookup> build_lookup(const LayoutTable& table, size_t index,
                                         bool is_subst, Budget& budget) {
    const Lookup* lookup = table.lookup(index);
    if (!lookup) return std::nullopt;

    // Port of `build_lookup_at`: charge the lookup itself before reading it, so
    // a font whose offsets alias one long subtable is bounded here.
    if (!budget.work(1)) return std::nullopt;
    if (!budget.work(lookup->subtable_offsets.size())) return std::nullopt;
    if (!budget.alloc<CachedSubtable>(lookup->subtable_offsets.size())) return std::nullopt;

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
        // GPOS has no reverse lookup; type 9 is its extension and never reverses.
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

        // Port of `is_extension`: GSUB's extension lookup is type 7, GPOS's
        // is type 9. Treating only 7 as an extension left every extension
        // subtable in GPOS unparsed, so a font that wraps its positioning in
        // one (SourceSansPro wraps all seven of its mark lookups) lost that
        // positioning entirely.
        if (lookup->lookup_type == (is_subst ? uint16_t(7) : uint16_t(9))) {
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
            // The substitution readers must be gated on `is_subst` exactly like
            // the positioning ones below: GPOS's extension type 4 is
            // MarkBasePos, and reading it as a GSUB ligature walked a mark
            // table's bytes as ligature sets (a 3.7 MB font never finished).
            if (is_subst && real_type == 1) ok = read_single_subst(inner, subtable);
            if (is_subst && real_type == 2) ok = read_multiple_subst(inner, subtable);
            if (is_subst && real_type == 3) ok = read_alternate_subst(inner, subtable);
            if (is_subst && real_type == 4) {
                ok = read_ligature_subst(inner, subtable, budget);
            }
            if (is_subst && real_type == 8) {
                ok = read_reverse_chain_subst(inner, subtable);
                cached.is_reversed = true;
            }
            if (!is_subst && real_type == 1) ok = read_single_pos(inner, subtable);
            if (!is_subst && real_type == 2) ok = read_pair_pos(inner, subtable);
            if (!is_subst && real_type == 3) ok = read_cursive_pos(inner, subtable);
            if (!is_subst && real_type == 4) ok = read_mark_base_pos(inner, subtable);
            if (!is_subst && real_type == 5) ok = read_mark_lig_pos(inner, subtable);
            if (!is_subst && real_type == 6) ok = read_mark_mark_pos(inner, subtable);
        } else if (is_subst && lookup->lookup_type == 1) {
            ok = read_single_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 2) {
            ok = read_multiple_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 3) {
            ok = read_alternate_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 4) {
            ok = read_ligature_subst(data, subtable, budget);
        } else if (is_subst && lookup->lookup_type == 8) {
            ok = read_reverse_chain_subst(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 1) {
            ok = read_single_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 2) {
            ok = read_pair_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 3) {
            ok = read_cursive_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 4) {
            ok = read_mark_base_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 5) {
            ok = read_mark_lig_pos(data, subtable);
        } else if (!is_subst && lookup->lookup_type == 6) {
            ok = read_mark_mark_pos(data, subtable);
        } else if ((is_subst && lookup->lookup_type == 5) || (!is_subst && lookup->lookup_type == 7)) {
            // SequenceContext: formats 1, 2 and 3.
            const auto format = Uints::at(data, 0, 1, 2);
            const uint32_t f = format.has_value() ? format->get(0).value() : 0;
            if (f == 1) ok = read_sequence_context_1(data, subtable, budget);
            else if (f == 2) ok = read_sequence_context_2(data, subtable, budget);
            else if (f == 3) ok = read_sequence_context_3(data, subtable);
        } else if ((is_subst && lookup->lookup_type == 6) || (!is_subst && lookup->lookup_type == 8)) {
            // ChainedSequenceContext: formats 1, 2 and 3.
            const auto format = Uints::at(data, 0, 1, 2);
            const uint32_t f = format.has_value() ? format->get(0).value() : 0;
            if (f == 1) ok = read_chained_sequence_context_1(data, subtable, budget);
            else if (f == 2) ok = read_chained_sequence_context_2(data, subtable, budget);
            else if (f == 3) ok = read_chained_sequence_context_3(data, subtable);
        }

        if (!ok) continue;
        fill_digest_from_coverage(subtable);
        cached.digest.union_with(subtable.digest);
        // Port of `digest_second`: a subtable that does not override it answers
        // `SetDigest::full` — the conservative default, because a lookup that
        // reads a second glyph anywhere may match anywhere. The port has no
        // per-kind `digest_second` yet, so every subtable takes the default and
        // the lookup-level digest is full. That is what the Rust default does;
        // a lookup that *narrowed* it would apply less often, never more.
        cached.digest_second = SetDigest::full();
        cached.subtables.push_back(std::move(subtable));
    }

    return cached;
}


} // namespace harfrust::ot
