// Port of harfrust-0.16.1/src/ot/map.rs (the map structures and the lookup
// collector).
//
// `OtMap` turns the features a shaper asked for into an ordered, deduplicated
// list of lookups per table, each carrying the mask and joiner flags the
// matcher needs. `OtMapBuilder` needs a `ShaperFont` and the whole `OtData`, so
// it comes with the shaper; the pieces here are the data it builds and the
// collector that merges lookup references, which is where the subtle rules live.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "types.hpp"

namespace harfrust::ot {

/// Port of `OtMap::MAX_BITS` / `MAX_VALUE`: the largest feature value the map
/// can encode, which also marks "pick a random alternate".
inline constexpr uint32_t OT_MAP_MAX_BITS = 8;
inline constexpr uint32_t OT_MAP_MAX_VALUE = (uint32_t(1) << OT_MAP_MAX_BITS) - 1;

/// Port of `type Mask = u32`.
using Mask = uint32_t;

/// The bit reserved for features that apply to the whole buffer.
inline constexpr Mask GLOBAL_BIT_MASK = Mask(1) << 31;
inline constexpr uint32_t GLOBAL_BIT_SHIFT = 31;

/// Port of the `F_*` feature flags.
namespace feature_flags {
inline constexpr uint32_t F_NONE = 0x0000;
/// Applies to all characters; no mask bit is allocated for it.
inline constexpr uint32_t F_GLOBAL = 0x0001;
/// Has a fallback implementation, so it gets a mask bit even when not found.
inline constexpr uint32_t F_HAS_FALLBACK = 0x0002;
/// Do not skip ZWNJ when matching context.
inline constexpr uint32_t F_MANUAL_ZWNJ = 0x0004;
/// Do not skip ZWJ when matching input.
inline constexpr uint32_t F_MANUAL_ZWJ = 0x0008;
inline constexpr uint32_t F_MANUAL_JOINERS = F_MANUAL_ZWNJ | F_MANUAL_ZWJ;
inline constexpr uint32_t F_GLOBAL_MANUAL_JOINERS = F_GLOBAL | F_MANUAL_JOINERS;
inline constexpr uint32_t F_GLOBAL_HAS_FALLBACK = F_GLOBAL | F_HAS_FALLBACK;
/// If not in the LangSys, search the whole feature list and take the first.
inline constexpr uint32_t F_GLOBAL_SEARCH = 0x0010;
/// Pick a random alternate glyph from an `AlternateSubst` subtable.
inline constexpr uint32_t F_RANDOM = 0x0020;
/// Keep lookup application inside one syllable.
inline constexpr uint32_t F_PER_SYLLABLE = 0x0040;
} // namespace feature_flags

/// Port of `FeatureMap`: one requested feature, resolved against both tables.
struct FeatureMap {
    read_fonts::types::Tag tag;
    /// The feature index in GSUB and GPOS, when the feature is there.
    std::optional<uint16_t> index[2];
    /// The stage each table applies it in.
    size_t stage[2] = {0, 0};
    /// The shift of this feature's mask bits.
    uint32_t shift = 0;
    /// The bits this feature sets.
    Mask mask = 0;
    /// The mask for value == 1, for quick access.
    Mask one_mask = 0;
    /// True when the feature was not found and needs its fallback.
    bool needs_fallback = false;
    bool is_global = false;
    bool auto_zwnj = false;
    bool auto_zwj = false;
    bool random = false;
    bool per_syllable = false;

    /// Port of `Ord for FeatureMap`: by tag only, so features sort stably by tag.
    friend bool operator<(const FeatureMap& a, const FeatureMap& b) { return a.tag < b.tag; }
};

/// Port of `LookupMap`: one lookup to apply, with the mask and flags.
struct LookupMap {
    uint16_t index = 0;
    bool auto_zwnj = false;
    bool auto_zwj = false;
    bool random = false;
    Mask mask = 0;
    bool per_syllable = false;

    /// Port of the derived `Ord`: the field order matters, because the stage
    /// sort relies on it to keep the first reference (see `LookupCollector`).
    friend bool operator<(const LookupMap& a, const LookupMap& b) {
        if (a.index != b.index) return a.index < b.index;
        if (a.auto_zwnj != b.auto_zwnj) return a.auto_zwnj < b.auto_zwnj;
        if (a.auto_zwj != b.auto_zwj) return a.auto_zwj < b.auto_zwj;
        if (a.random != b.random) return a.random < b.random;
        if (a.mask != b.mask) return a.mask < b.mask;
        return a.per_syllable < b.per_syllable;
    }
    friend bool operator==(const LookupMap& a, const LookupMap& b) {
        return a.index == b.index && a.auto_zwnj == b.auto_zwnj && a.auto_zwj == b.auto_zwj &&
               a.random == b.random && a.mask == b.mask && a.per_syllable == b.per_syllable;
    }
};

/// Port of `StageMap`: where a stage ends in the lookup list.
struct StageMap {
    /// Cumulative: the lookup count after this stage.
    size_t last_lookup = 0;
    /// The pause function, which the shaper supplies; `nullptr` means none.
    void* pause_func = nullptr;
};

/// Port of `LookupCollector`.
///
/// Features may share lookups and may list one any number of times, so the
/// references of a stage are merged as they are added: a stage holds each
/// lookup of the table at most once, carrying the union of their masks and the
/// intersection of their joiner flags.
class LookupCollector {
public:
    /// Port of `LookupCollector::new`.
    explicit LookupCollector(uint16_t lookup_count);

    /// Port of `LookupCollector::add`: a reference to `lookup` from the current
    /// stage. One to a lookup the table does not have is ignored.
    void add(const LookupMap& lookup);

    /// Port of `LookupCollector::finish_stage`: gives the stage's lookups their
    /// merged masks and flags, sorts them, and returns where the next stage
    /// starts.
    size_t finish_stage();

    /// The lookups collected so far, in stage order.
    [[nodiscard]] const std::vector<LookupMap>& lookups() const { return lookups_; }

private:
    struct MergedLookup {
        size_t position = SIZE_MAX;
        Mask mask = 0;
        bool auto_zwnj = true;
        bool auto_zwj = true;
    };

    std::vector<LookupMap> lookups_;
    /// Where the current stage starts in `lookups_`.
    size_t stage_start_ = 0;
    /// Per lookup index of the table: its entry and the merged flags so far.
    std::vector<MergedLookup> merged_;
};

} // namespace harfrust::ot
