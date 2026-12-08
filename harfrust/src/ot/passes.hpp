// Port of harfrust-0.16.1/src/ot/layout.rs's pass loops: applying a lookup over
// the whole buffer, forwards or backwards.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "ot/apply.hpp"
#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

/// Port of `apply_forward`: scans forward for a glyph the lookup may touch and
/// applies it, advancing past what was consumed.
bool apply_forward(ApplyContext& ctx, const CachedLookup& lookup);

/// Port of `apply_backward`: the reverse-lookup pass, which searches backwards
/// and applies in place.
bool apply_backward(ApplyContext& ctx, const CachedLookup& lookup);

/// Port of `apply_string`: runs one lookup over the whole buffer, choosing the
/// direction and whether the output mode is needed.
bool apply_string(ApplyContext& ctx, const CachedLookup& lookup);

/// Port of `LayoutTable::IN_PLACE`: GSUB rewrites through the output buffer,
/// GPOS positions in place.
[[nodiscard]] constexpr bool is_in_place(LayoutTableKind kind) {
    return kind == LayoutTableKind::Gpos;
}

} // namespace harfrust::ot
