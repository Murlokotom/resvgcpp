// Port of harfrust-0.16.1/src/ot/layout.rs's `apply_layout_table` and of the
// `gsub::substitute` / `gpos::position` wrappers.

#include "ot/gsub/mod.hpp"

#include <vector>

#include "budget.hpp"
#include <cstdio>
#include <cstdlib>

#include "ot/passes.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"

namespace harfrust::ot {

namespace {

/// The lookup budget a real caller derives from the table size.
Budget budget_of(const LayoutTable& table) {
    return Budget::for_table_bytes(table.data().size());
}

/// Port of `LookupCache`: every lookup of one table, built at most once.
///
/// Upstream stores `Vec<Once<Option<Box<CachedLookupRef>>>>`; the port keeps the
/// same laziness in a map because a lookup index need not be dense here and the
/// only cost that matters is "do not rebuild it per application".
class LookupCache {
public:
    explicit LookupCache(const LayoutTable& table, bool is_subst)
        : table_(&table), is_subst_(is_subst) {}

    /// Port of `LookupCache::get`.
    [[nodiscard]] const CachedLookup* get(uint16_t index) {
        const auto it = cache_.find(index);
        if (it != cache_.end()) return it->second ? &*it->second : nullptr;
        Budget budget = Budget::for_table_bytes(table_->data().size());
        auto built = build_lookup(*table_, index, is_subst_, budget);
        auto& slot = cache_[index];
        slot = std::move(built);
        return slot ? &*slot : nullptr;
    }

private:
    const LayoutTable* table_ = nullptr;
    bool is_subst_ = false;
    std::unordered_map<uint16_t, std::optional<CachedLookup>> cache_;
};

/// Port of `set_glyph_props<SET_DIGEST>`.
template <bool SET_DIGEST>
void set_glyph_props(const OtData* ot, Buffer& buffer) {
    buffer.assert_gsubgpos_vars();

    const size_t len = buffer.len();
    auto& infos = buffer.glyph_infos_mut();
    for (size_t i = 0; i < len && i < infos.size(); ++i) {
        if (SET_DIGEST) buffer.digest.add(infos[i].glyph_id);
        // Without GDEF every glyph is unclassified, which `OtData::glyph_props`
        // answers for a null table too.
        infos[i].set_glyph_props(ot != nullptr ? ot->glyph_props(infos[i].glyph_id) : 0);
        infos[i].set_lig_props(0);
    }
}

/// Port of the pause call in `apply_layout_table`: `None` fails the buffer, and
/// `Some(true)` means the pause may have changed the glyphs, so the digest is
/// refreshed. `Some(false)` skips the update, as upstream does.
void run_pause(void* pause_func, const ShapePlan& plan, const ShaperFont& font, Buffer& buffer) {
    auto fn = reinterpret_cast<PauseFn>(pause_func);
    const std::optional<bool> changed = fn(plan, font, buffer);
    if (!changed.has_value()) {
        buffer.index_failed();
        return;
    }
    if (*changed) buffer.update_digest();
}

} // namespace

void substitute_start(const ShaperFont& font, Buffer& buffer) {
    set_glyph_props<false>(font.layout().ot, buffer);
}

void substitute_start_with_digest(const ShaperFont& font, Buffer& buffer) {
    buffer.digest = SetDigest();
    set_glyph_props<true>(font.layout().ot, buffer);
}

void apply_layout_table(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer,
                        const LayoutTable* table) {
    const harfrust::LayoutData font_layout = font.layout();
    const ot::LayoutData apply_layout{font_layout.ot, font_layout.units_per_em};
    ApplyContext ctx(ot::LayoutTableKind::Gsub, apply_layout, Scale::default_(), buffer);
    ctx.table = table;
    ctx.is_subst = true;

    if (table == nullptr) {
        // A font without the table still runs the stage pauses, which is what
        // upstream does.
        for (size_t stage_index = 0; stage_index < plan.ot_map.stages(ot::LayoutTableKind::Gsub).size();
             ++stage_index) {
            const auto& stage = plan.ot_map.stages(ot::LayoutTableKind::Gsub)[stage_index];
            if (stage.pause_func != nullptr) {
                run_pause(stage.pause_func, plan, font, buffer);
            }
        }
        return;
    }

    LookupCache lookups(*table, true);
    for (size_t stage_index = 0;
         stage_index < plan.ot_map.stages(ot::LayoutTableKind::Gsub).size(); ++stage_index) {
        const auto [begin, end] =
            plan.ot_map.stage_lookup_range(ot::LayoutTableKind::Gsub, stage_index);
        for (size_t li = begin; li < end; ++li) {
            const LookupMap& lookup_map = plan.ot_map.lookup(ot::LayoutTableKind::Gsub, li);

            const CachedLookup* lookup = lookups.get(lookup_map.index);
            if (lookup == nullptr) continue;

            if (lookup->digest.may_intersect(buffer.digest) ||
                lookup->digest_second.may_intersect(buffer.digest)) {
                ctx.lookup_index = lookup_map.index;
                ctx.set_lookup_mask(lookup_map.mask);
                ctx.auto_zwj = lookup_map.auto_zwj;
                ctx.auto_zwnj = lookup_map.auto_zwnj;
                ctx.random = lookup_map.random;
                ctx.per_syllable = lookup_map.per_syllable;

                apply_string(ctx, *lookup);
            }
        }

        const auto& stage = plan.ot_map.stages(ot::LayoutTableKind::Gsub)[stage_index];
        if (stage.pause_func != nullptr) {
            run_pause(stage.pause_func, plan, font, buffer);
        }
    }
}

void substitute(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer) {
    const auto* table = font.layout().ot != nullptr ? font.layout().ot->gsub() : nullptr;
    apply_layout_table(plan, font, buffer, table);
}

void position(const ShapePlan& plan, const ShaperFont& font, Buffer& buffer) {
    const auto* table = font.layout().ot != nullptr ? font.layout().ot->gpos() : nullptr;

    const harfrust::LayoutData font_layout = font.layout();
    const ot::LayoutData apply_layout{font_layout.ot, font_layout.units_per_em};
    ApplyContext ctx(ot::LayoutTableKind::Gpos, apply_layout, Scale::default_(), buffer);
    ctx.table = table;
    ctx.is_subst = false;

    std::optional<LookupCache> gpos_lookups;
    if (table != nullptr) gpos_lookups.emplace(*table, false);
    for (size_t stage_index = 0;
         stage_index < plan.ot_map.stages(ot::LayoutTableKind::Gpos).size(); ++stage_index) {
        if (table != nullptr) {
            const auto [begin, end] =
                plan.ot_map.stage_lookup_range(ot::LayoutTableKind::Gpos, stage_index);
            for (size_t li = begin; li < end; ++li) {
                const LookupMap& lookup_map = plan.ot_map.lookup(ot::LayoutTableKind::Gpos, li);

                const CachedLookup* lookup = gpos_lookups->get(lookup_map.index);
                if (lookup == nullptr) continue;

                if (lookup->digest.may_intersect(buffer.digest) ||
                    lookup->digest_second.may_intersect(buffer.digest)) {
                    ctx.lookup_index = lookup_map.index;
                    ctx.set_lookup_mask(lookup_map.mask);
                    ctx.auto_zwj = lookup_map.auto_zwj;
                    ctx.auto_zwnj = lookup_map.auto_zwnj;
                    ctx.random = lookup_map.random;
                    ctx.per_syllable = lookup_map.per_syllable;
                    apply_string(ctx, *lookup);
                }
            }
        }

        const auto& stage = plan.ot_map.stages(ot::LayoutTableKind::Gpos)[stage_index];
        if (stage.pause_func != nullptr) {
            run_pause(stage.pause_func, plan, font, buffer);
        }
    }
}

} // namespace harfrust::ot
