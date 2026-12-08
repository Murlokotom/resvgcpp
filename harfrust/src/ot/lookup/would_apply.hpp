// Port of the `would_apply` half of harfrust's lookup layer.
//
// The Indic shaper asks a question before shaping: *would* this feature
// substitute this glyph sequence, without actually substituting it? The answer
// decides reph placement, pre-base forms and half forms, so it has to come from
// the same lookups the shaper will run — guessing from the font's feature list
// is not enough.
//
// Only the substitution kinds the Indic features (`rphf`, `pref`, `blwf`,
// `pstf`, `vatu`) reach are answered. A positioning subtable returns `None`,
// which upstream treats the same way.

#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace harfrust::ot {

class CachedLookup;
class CachedSubtable;
struct Coverage;

/// Port of `WouldApplyContext`.
struct WouldApplyContext {
    std::span<const uint32_t> glyphs;
    bool zero_context = false;
    /// The buffer's remaining operations, which the walks draw on.
    int32_t* max_ops = nullptr;

    /// Port of `charge`: false once the operations are spent.
    ///
    /// Rust does `saturating_sub` and then compares to zero, so a count larger
    /// than the remainder clamps to `i32::MIN` and the walk stops. C++ signed
    /// overflow is undefined, hence the wider type.
    bool charge(size_t count) const {
        if (max_ops == nullptr) return true;
        const int64_t n = count > size_t(INT64_MAX) ? INT64_MAX : int64_t(count);
        const int64_t left = std::max(int64_t(INT32_MIN), int64_t(*max_ops) - n);
        *max_ops = int32_t(left);
        return left >= 0;
    }
};

/// Port of `CachedSubtableKind::would_apply`: `nullopt` for a positioning
/// subtable.
[[nodiscard]] bool subtable_would_apply(const CachedSubtable& subtable,
                                        const WouldApplyContext& ctx, const Coverage& coverage);

/// Port of `CachedLookup::would_apply`.
[[nodiscard]] bool lookup_would_apply(const CachedLookup& lookup, const WouldApplyContext& ctx);

} // namespace harfrust::ot
