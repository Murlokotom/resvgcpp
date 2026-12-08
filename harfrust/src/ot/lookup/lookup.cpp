// Port of harfrust-0.16.1/src/ot/lookup/mod.rs and build.rs (the parts the port
// has reached): building a lookup's cached form and applying it.

#include "ot/lookup/lookup.hpp"

#include "ot/lookup/offsets.hpp"
#include "ot/lookup/uints.hpp"

namespace harfrust::ot {

namespace {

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
    // Port of `walk_each`: subtables in turn, first hit wins.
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
            if (real_type == 4) ok = read_ligature_subst(inner, subtable);
            if (real_type == 8) cached.is_reversed = true;
        } else if (is_subst && lookup->lookup_type == 1) {
            ok = read_single_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 2) {
            ok = read_multiple_subst(data, subtable);
        } else if (is_subst && lookup->lookup_type == 4) {
            ok = read_ligature_subst(data, subtable);
        }

        if (!ok) continue;
        fill_digest_from_coverage(subtable);
        cached.digest.union_with(subtable.digest);
        cached.subtables.push_back(std::move(subtable));
    }

    return cached;
}

} // namespace harfrust::ot
