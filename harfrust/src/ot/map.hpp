// Port of harfrust-0.16.1/src/ot/map.rs (the map structures and the lookup
// collector).
//
// `OtMap` turns the features a shaper asked for into an ordered, deduplicated
// list of lookups per table, each carrying the mask and joiner flags the
// matcher needs. `OtMapBuilder` needs a `ShaperFont` and the whole `OtData`, so
// it comes with the shaper; the pieces here are the data it builds and the
// collector that merges lookup references, which is where the subtle rules live.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "fixed.hpp"
#include "language.hpp"
#include "ot/layout.hpp"
#include "ot/mod.hpp"
#include "script.hpp"
#include "shaper_font.hpp"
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
    /// `harfrust::Tag`, which is what the planner compares with.
    harfrust::Tag tag;
    /// The feature index in GSUB and GPOS, when the feature is there.
    std::array<std::optional<uint16_t>, 2> index{};
    /// The stage each table applies it in.
    std::array<size_t, 2> stage{0, 0};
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

/// Port of `OtMap`'s public surface: what a compiled plan asks of the map.
///
/// The builder and the collector fill it; shaping only ever reads it.
class OtMap {
public:
    /// Port of `get_global_mask`.
    [[nodiscard]] Mask get_global_mask() const { return global_mask_; }

    /// Port of `found_script`: whether the table matched a script tag that was
    /// asked for, rather than falling back to `DFLT`.
    [[nodiscard]] bool found_script(LayoutTableKind kind) const {
        return found_script_[index_of(kind)];
    }

    /// Port of `chosen_script`: the script tag the table actually selected.
    [[nodiscard]] std::optional<read_fonts::types::Tag> chosen_script(LayoutTableKind kind) const {
        return chosen_script_[index_of(kind)];
    }

    /// Port of `get_mask`: the mask and shift of a feature, `(0, 0)` when the
    /// map has no such feature.
    [[nodiscard]] std::pair<Mask, uint32_t> get_mask(harfrust::Tag tag) const;

    /// Port of `get_1_mask`.
    [[nodiscard]] Mask get_1_mask(harfrust::Tag tag) const;

    /// Port of `is_global`.
    [[nodiscard]] bool is_global(harfrust::Tag tag) const;

    /// Port of `needs_fallback`.
    [[nodiscard]] bool needs_fallback(harfrust::Tag tag) const;

    /// Port of `get_feature_index`: the feature's index in one table.
    [[nodiscard]] std::optional<uint16_t> get_feature_index(LayoutTableKind kind,
                                                            harfrust::Tag tag) const;

    /// Port of `get_feature_stage`.
    [[nodiscard]] std::optional<size_t> get_feature_stage(LayoutTableKind kind,
                                                          harfrust::Tag tag) const;

    /// Port of `stages`.
    [[nodiscard]] const std::vector<StageMap>& stages(LayoutTableKind kind) const {
        return stages_[index_of(kind)];
    }

    /// Port of `lookup`.
    [[nodiscard]] const LookupMap& lookup(LayoutTableKind kind, size_t index) const {
        return lookups_[index_of(kind)][index];
    }

    /// Port of `stage_lookup_range`.
    [[nodiscard]] std::pair<size_t, size_t> stage_lookup_range(LayoutTableKind kind,
                                                               size_t stage) const;

    /// Port of `feature_variations`.
    [[nodiscard]] const std::array<std::optional<uint32_t>, 2>& feature_variations() const {
        return feature_variations_;
    }

    /// Port of `lookup_coords`. The port has no variable fonts, so the lookup
    /// variations are never resolved and this is always empty.
    [[nodiscard]] std::optional<std::span<const font_types::F2Dot14>> lookup_coords()
        const {
        return std::nullopt;
    }

    /// The features the map keeps, sorted by tag. Only the builder reads it.
    [[nodiscard]] const std::vector<FeatureMap>& features() const { return features_; }

private:
    friend class OtMapBuilder;

    std::array<bool, 2> found_script_{};
    std::array<std::optional<read_fonts::types::Tag>, 2> chosen_script_{};
    Mask global_mask_ = GLOBAL_BIT_MASK;
    std::vector<FeatureMap> features_;
    std::array<std::vector<LookupMap>, 2> lookups_{};
    std::array<std::vector<StageMap>, 2> stages_{};
    std::array<std::optional<uint32_t>, 2> feature_variations_{};
};

/// Port of `LookupCollector`, forward-declared for `OtMapBuilder`.
class LookupCollector;

/// Port of `OtMapBuilder`: the half of `map.rs` that turns requested features
/// into an `OtMap`.
class OtMapBuilder {
public:
    /// Port of `OtMapBuilder::new`.
    OtMapBuilder(const harfrust::LayoutData& layout, std::optional<harfrust::Script> script,
                 const harfrust::Language* language);

    /// Port of `chosen_script`.
    [[nodiscard]] std::optional<read_fonts::types::Tag> chosen_script(
        LayoutTableKind kind) const {
        return chosen_script_[index_of(kind)];
    }

    /// Port of `has_feature`.
    [[nodiscard]] bool has_feature(harfrust::Tag tag) const;

    /// Port of `add_feature`.
    void add_feature(harfrust::Tag tag, uint32_t flags, uint32_t value);

    /// Port of `enable_feature`.
    void enable_feature(harfrust::Tag tag, uint32_t flags, uint32_t value) {
        add_feature(tag, flags | feature_flags::F_GLOBAL, value);
    }

    /// Port of `disable_feature`.
    void disable_feature(harfrust::Tag tag) {
        add_feature(tag, feature_flags::F_GLOBAL, 0);
    }

    /// Port of `add_gsub_pause` / `add_gpos_pause`.
    void add_gsub_pause(void* pause) { add_pause(LayoutTableKind::Gsub, pause); }
    void add_gpos_pause(void* pause) { add_pause(LayoutTableKind::Gpos, pause); }

    /// Port of `compile`.
    [[nodiscard]] OtMap compile();

    /// Port of the `is_simple` flag: the planner clears it when a feature hook
    /// or a user feature is present, which is what makes the sort order
    /// observable.
    bool is_simple = false;

private:
    /// Port of `FeatureInfo`.
    struct FeatureInfo {
        read_fonts::types::Tag tag;
        size_t seq = 0;
        uint32_t max_value = 1;
        uint32_t flags = feature_flags::F_NONE;
        uint32_t default_value = 0;
        std::array<size_t, 2> stage{0, 0};

        friend bool operator<(const FeatureInfo& a, const FeatureInfo& b) {
            if (a.tag.value != b.tag.value) return a.tag.value < b.tag.value;
            return a.seq < b.seq;
        }
    };

    /// Port of `StageInfo`.
    struct StageInfo {
        size_t index = 0;
        void* pause_func = nullptr;
    };

    void add_pause(LayoutTableKind kind, void* pause);
    void dedup_feature_infos();
    [[nodiscard]] std::vector<std::array<std::optional<uint16_t>, 2>> find_language_features()
        const;
    void collect_feature_maps(
        const std::array<std::optional<read_fonts::types::Tag>, 2>& required_tag,
        std::vector<FeatureMap>& out, std::array<size_t, 2>& required_stage, Mask& global_mask);
    void collect_lookup_stages(const std::vector<FeatureMap>& features,
                               const std::array<std::optional<uint16_t>, 2>& required_index,
                               const std::array<size_t, 2>& required_stage, OtMap& out);
    bool add_lookups(LookupCollector& lookups, LayoutTableKind kind, uint16_t feature_index,
                     uint32_t mask, bool auto_zwnj, bool auto_zwj, bool random,
                     bool per_syllable) const;

    harfrust::LayoutData layout_;
    std::array<bool, 2> found_script_{};
    std::array<std::optional<uint16_t>, 2> script_index_{};
    std::array<std::optional<read_fonts::types::Tag>, 2> chosen_script_{};
    std::array<std::optional<uint16_t>, 2> lang_index_{};
    std::array<size_t, 2> current_stage_{};
    std::vector<FeatureInfo> feature_infos_;
    std::array<std::vector<StageInfo>, 2> stages_{};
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
