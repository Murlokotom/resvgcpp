// Port of the `would_apply` half of harfrust's lookup layer, for the kinds the
// Indic features reach.

#include "ot/lookup/would_apply.hpp"

#include <algorithm>

#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

bool subtable_would_apply(const CachedSubtable& subtable, const WouldApplyContext& ctx,
                          const Coverage& coverage) {
    using K = SubtableKind;
    switch (subtable.kind) {
        // These substitute a single glyph: the answer is "yes" when the run is
        // exactly that glyph and the coverage has it.
        case K::SingleSubst1:
        case K::SingleSubst2:
        case K::MultipleSubst:
        case K::AlternateSubst:
        case K::ReverseChainSubst:
            return ctx.glyphs.size() == 1 && coverage.covers(ctx.glyphs[0]);

        // A ligature needs the whole component sequence.
        case K::LigatureSubst: {
            if (ctx.glyphs.empty()) return false;
            const auto index = coverage.get(ctx.glyphs[0]);
            if (!index.has_value()) return false;
            if (size_t(*index) >= subtable.payload_as<LigatureSubst>().sets.size()) return false;
            const auto& set = subtable.payload_as<LigatureSubst>().sets[*index];
            if (!ctx.charge(set.size())) return false;
            for (const Ligature& lig : set) {
                if (ctx.glyphs.size() != lig.components.size() + 1) continue;
                bool all = true;
                for (size_t i = 0; i < lig.components.size(); ++i) {
                    if (lig.components[i] != ctx.glyphs[i + 1]) {
                        all = false;
                        break;
                    }
                }
                if (all) return true;
            }
            return false;
        }

        default:
            // Positioning, context and anything else: upstream answers `None`.
            return false;
    }
}

bool lookup_would_apply(const CachedLookup& lookup, const WouldApplyContext& ctx) {
    if (ctx.glyphs.empty()) return false;
    const uint32_t glyph = ctx.glyphs[0];
    if (!lookup.digest.may_have(glyph)) return false;
    if (!ctx.charge(1 + lookup.subtables.size())) return false;
    for (const CachedSubtable& subtable : lookup.subtables) {
        if (subtable.digest.may_have(glyph) &&
            subtable_would_apply(subtable, ctx, subtable.coverage)) {
            return true;
        }
    }
    return false;
}

} // namespace harfrust::ot
