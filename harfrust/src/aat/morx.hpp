// Port of harfrust-0.16.1/src/aat/morx.rs, the cache half.
//
// A `MorphTableCache` flattens every chain's subtables into one list (each entry
// remembering its chain), so the apply pass walks one flat array and only
// notices a chain boundary when the index changes. Each subtable precomputes the
// glyph set, digest, class cache and safe-to-break slice the apply pass needs.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "aat/common.hpp"
#include "aat/map.hpp"
#include "cache.hpp"
#include "set_digest.hpp"
#include "tables/mort.hpp"
#include "tables/morx.hpp"
#include "aat/kerx.hpp"
#include "u32_set.hpp"

namespace harfrust::aat {

/// Port of `MorphSubtableDescriptor`: the flattened filter state.
struct MorphSubtableDescriptor {
    uint32_t chain_index = 0;
    uint32_t coverage = 0;
    uint32_t sub_feature_flags = 0;
};

/// Port of `MorphSubtableCache`.
struct MorphSubtableCache {
    uint64_t start_end_safe_to_break = 0;
    SafeToBreakSubtable safe_to_break_slice;
    U32Set glyph_set;
    SetDigest glyph_digest;
    /// Port of `second_set`: present only for the machines that can be gated.
    std::optional<U32Set> second_set;
    ClassCache class_cache;
    /// Port of `MorphSubtableKind`: whichever table supplied this subtable.
    ///
    /// Upstream is an enum with a `Morx` and a `Mort` variant; the port keeps the
    /// two parsed kinds and a flag, because the apply pass only needs to know
    /// which one to read.
    std::optional<read_fonts::tables::morx::SubtableKind> morx_kind;
    std::optional<read_fonts::tables::mort::SubtableKind> mort_kind;
};

/// Port of `MorphTableCache`.
struct MorphTableCache {
    SafeToBreakAccel safe_to_break;
    std::vector<MorphSubtableCache> subtables;
    std::vector<MorphSubtableDescriptor> descriptors;

    MorphTableCache() = default;

    /// Port of `MorphTableCache::new_morx`.
    static MorphTableCache new_morx(const read_fonts::tables::morx::Morx& morx,
                                    uint32_t num_glyphs);
    /// Port of `MorphTableCache::new_mort`.
    static MorphTableCache new_mort(const read_fonts::tables::mort::Mort& mort,
                                    uint32_t num_glyphs);
};

/// Port of `morx::compile_flags`: fill `m.chain_flags` from the selected
/// features, one entry per chain.
void compile_flags(const AatData& aat, const AatMapBuilder& builder, AatMap& m);

/// Port of `morx::apply`, called from the substitution pass.
bool apply_morx(const ShapePlan& plan, const LayoutData& layout, Scale scale,
                const AatMap& map,
                Buffer& buffer);

/// Port of `aat::layout::substitute`'s trace of which pass ran: used by
/// `shape.cpp` to pick morx over GSUB.
[[nodiscard]] bool is_morx_blocklisted(uint32_t morx_len, uint32_t gsub_len, uint32_t gdef_len);

} // namespace harfrust::aat
