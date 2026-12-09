// Port of harfrust-0.16.1/src/ot/lookup/mod.rs: the lookup and subtable
// containers and their dispatch.
//
// A lookup is a list of subtables plus a digest of the glyphs they can touch.
// `apply_forward` scans the buffer for a glyph the digest may contain, then asks
// the lookup to apply; the first subtable whose coverage contains the glyph
// wins. The port keeps that shape so the pass loops read like upstream.


#include <cstdio>
#include <cstdlib>

#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

bool CachedSubtable::apply(ApplyContext& ctx, uint32_t index) const {
    switch (kind) {
        case SubtableKind::SingleSubst1: {
            const GlyphInfo* cur = ctx.buffer->cur(0);
            if (!cur) return false;
            ctx.replace_glyph(payload_as<SingleSubst1>().apply(cur->glyph_id));
            return true;
        }
        case SubtableKind::SingleSubst2: {
            const auto glyph = payload_as<SingleSubst2>().apply(index);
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
        case SubtableKind::MarkBasePos:
            return apply_mark_base_pos(ctx, index);
        case SubtableKind::MarkLigPos:
            return apply_mark_lig_pos(ctx, index);
        case SubtableKind::MarkMarkPos:
            return apply_mark_mark_pos(ctx, index);
        case SubtableKind::ChainContextRules:
            return apply_chain_rules(ctx, index);
        case SubtableKind::ChainContextCoverage:
            return apply_chain_coverage(ctx, index);
    }
    return false;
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


} // namespace harfrust::ot
