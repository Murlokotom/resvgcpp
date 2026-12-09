// Port of harfrust-0.16.1/src/ot/lookup/gsub.rs: the GSUB subtable appliers.
//
// Each one rewrites the buffer through the output mode `Buffer` provides:
// `replace_glyph` for a 1:1 substitution, `output_glyph_for_component` for a
// multiplication, `ligate_input` for a ligature.


#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

bool CachedSubtable::apply_alternate_subst(ApplyContext& ctx, uint32_t index) const {
    const AlternateSubst& alternate = payload_as<AlternateSubst>();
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
    const ReverseChainSubst& reverse = payload_as<ReverseChainSubst>();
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
    MatchFn back_fn = [&reverse](GlyphInfo& info, uint32_t at) {
        if (at >= reverse.backtrack.size()) return false;
        return reverse.backtrack[at].covers(info.glyph_id);
    };
    std::vector<uint32_t> back_indices(reverse.backtrack.size());
    for (size_t i = 0; i < back_indices.size(); ++i) back_indices[i] = uint32_t(i);

    MatchFn look_fn = [&reverse](GlyphInfo& info, uint32_t at) {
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
    const MultipleSubst& multiple = payload_as<MultipleSubst>();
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
    const LigatureSubst& ligature = payload_as<LigatureSubst>();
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


} // namespace harfrust::ot
