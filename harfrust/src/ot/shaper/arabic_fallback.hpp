// Port of harfrust-0.16.1/src/ot/shaper/arabic_fallback.rs (declarations).

#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "ot/map.hpp"
#include "ot/lookup/lookup.hpp"

namespace harfrust {
struct ShapePlan;
class ShaperFont;
class Buffer;
} // namespace harfrust

namespace harfrust::ot {

class ApplyContext;
class CachedLookup;

/// Port of `FallbackPlan`: the synthesised lookups a legacy Arabic font needs,
/// built lazily from the plan and the font.
struct FallbackPlan {
    /// Port of `FallbackLookup`: one synthesised lookup plus the mask it runs
    /// under.
    struct Lookup {
        Mask mask = 0;
        CachedLookup lookup;
    };
    std::vector<Lookup> lookups;

    /// Port of `FallbackPlan::new`.
    static std::optional<FallbackPlan> new_(const ShapePlan& plan, const ShaperFont& font);

    /// Port of `apply`.
    void apply(const ShaperFont& font, harfrust::Buffer& buffer) const;
};

/// Port of `apply_synthesized_subst_lookup`.
void apply_synthesized_subst_lookup(ApplyContext& ctx, const CachedLookup& lookup);

} // namespace harfrust::ot
