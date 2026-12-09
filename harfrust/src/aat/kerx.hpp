// Port of harfrust-0.16.1/src/aat/kerx.rs, the cache half.
//
// `KerxTableCache` precomputes, per subtable, what the apply pass needs to skip
// it: the first/second glyph sets, a digest of the first, the class cache the
// state machines memoise into, and the safe-to-break slices.
//
// Formats 1 and 4 additionally collect a *second* set that gates them: the
// glyph classes which can complete an action. When the machine's end-of-text or
// out-of-bounds column can act, no glyph set can gate it and the flag stays
// false, so the set is a filter and not a requirement.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "aat/common.hpp"
#include "cache.hpp"
#include "set_digest.hpp"
#include "tables/kerx.hpp"
#include "u32_set.hpp"

namespace harfrust::aat {

/// Adapter from `U32Set` to read-fonts' collector interface.
class U32SetCollector : public read_fonts::tables::aat::U32Collector {
public:
    explicit U32SetCollector(U32Set& set) : set_(&set) {}
    void insert(uint32_t value) override { set_->insert(value); }

private:
    U32Set* set_;
};

/// Port of `KerxSubtableCache`.
struct KerxSubtableCache {
    uint64_t start_end_safe_to_break = 0;
    /// This subtable's slice of the table's accelerator storage.
    SafeToBreakSubtable safe_to_break_slice;
    U32Set first_set;
    SetDigest first_digest;
    U32Set second_set;
    /// Port of `second_set_gates`: whether `second_set` can rule a run out.
    bool second_set_gates = false;
    ClassCache class_cache;
    read_fonts::tables::kerx::Subtable subtable;

    /// Port of `KerxSubtableCache::new`.
    KerxSubtableCache(const read_fonts::tables::kerx::Subtable& subtable, uint32_t num_glyphs,
                      SafeToBreakAccel& safe_to_break);

    /// Port of `retained_bytes`.
    [[nodiscard]] size_t retained_bytes() const;

    /// Whether the subtable's kind is one of the state machines (1 or 4).
    [[nodiscard]] bool is_state_machine() const;
};

/// Port of `KerxTableCache`.
struct KerxTableCache {
    std::vector<KerxSubtableCache> subtables;
    SafeToBreakAccel safe_to_break;

    KerxTableCache() = default;

    /// Port of `KerxTableCache::new`.
    static KerxTableCache new_(const read_fonts::tables::kerx::Kerx& kerx, uint32_t num_glyphs);
};

/// Port of `aat::layout::position`'s kerx half.
bool apply_kerx(const ShapePlan& plan, const LayoutData& layout, Scale scale, Buffer& buffer);

} // namespace harfrust::aat
