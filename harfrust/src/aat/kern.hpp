// Port of harfrust-0.16.1/src/aat/kern.rs, the table cache half.
//
// `KernTableCache` walks the four subtables once and precomputes, per subtable,
// what the apply pass needs to skip it cheaply:
//
//   * `first_set` / `second_set`: the glyphs the subtable can act on, so a run
//     with none of them skips the whole subtable;
//   * `first_digest`: the same set as a Bloom filter, so the test is one
//     comparison before it is a set intersection;
//   * `class_cache`: a memoised glyph -> class lookup (format 1 only);
//   * `pair_filter`: a 64x64 bit grid for format 0's low glyph ids;
//   * the safe-to-break accelerator slices (format 1 only).
//
// The cache also enforces the shared preprocessing budget upstream applies, so a
// font cannot make the set building arbitrarily expensive.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "aat/common.hpp"
#include "cache.hpp"
#include "set_digest.hpp"
#include "tables/kern.hpp"
#include "u32_set.hpp"

namespace harfrust::aat {

/// Port of `PairFilter`: a cheap negative test for pairs of low glyph ids.
class PairFilter {
public:
    /// Port of `PairFilter::insert`.
    void insert(uint32_t left, uint32_t right) {
        if ((left | right) < 256) rows_[left & 63] |= uint64_t(1) << (right & 63);
    }
    /// Port of `PairFilter::may_contain`.
    [[nodiscard]] bool may_contain(uint32_t left, uint32_t right) const {
        return (rows_[left & 63] & (uint64_t(1) << (right & 63))) != 0;
    }

private:
    std::array<uint64_t, 64> rows_{};
};

/// Port of `KernSubtableCache`.
struct KernSubtableCache {
    uint64_t start_end_safe_to_break = 0;
    /// This subtable's slice of the table's accelerator storage.
    SafeToBreakSubtable safe_to_break_slice;
    U32Set first_set;
    SetDigest first_digest;
    U32Set second_set;
    std::optional<ClassCache> class_cache;
    std::optional<PairFilter> pair_filter;
    read_fonts::tables::kern::Subtable subtable;

    /// Port of `KernSubtableCache::new`.
    KernSubtableCache(const read_fonts::tables::kern::Subtable& subtable, uint32_t num_glyphs,
                      SafeToBreakAccel& safe_to_break);

    /// Port of `retained_bytes`: the bytes this entry keeps for the font's
    /// lifetime, charged against the table's budget.
    [[nodiscard]] size_t retained_bytes() const;
};

/// Port of `KernTableCache`.
struct KernTableCache {
    std::vector<KernSubtableCache> subtables;
    /// The accelerator storage all `subtables` take slices of.
    SafeToBreakAccel safe_to_break;

    KernTableCache() = default;

    /// Port of `KernTableCache::new`.
    static KernTableCache new_(const read_fonts::tables::kern::Kern& kern, uint32_t num_glyphs);
};

/// Port of `apply` in `kern.rs`: run every applicable subtable over the buffer.
///
/// Returns false when the table is unusable, matching `Option<()>`; the caller
/// then leaves the buffer alone.
bool apply_kern(const ShapePlan& plan, const LayoutData& layout, Scale scale, Buffer& buffer);

/// Port of `apply_pair_kerning`.
void apply_pair_kerning(std::vector<GlyphPosition>& pos, size_t i, size_t j, int32_t kern,
                        bool horizontal, bool cross_stream, Scale scale);

} // namespace harfrust::aat
