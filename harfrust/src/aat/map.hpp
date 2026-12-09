// Port of harfrust-0.16.1/src/aat/map.rs (declarations).

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "aat/mod.hpp"
#include "language.hpp"
#include "ot/map.hpp"
#include "tag.hpp"
#include "feature.hpp"

namespace harfrust {
} // namespace harfrust

namespace harfrust::aat {

/// Port of `RangeFlags`: the flags active over a cluster range.
struct RangeFlags {
    ot::Mask flags = 0;
    uint32_t cluster_first = 0;
    /// `end - 1`.
    uint32_t cluster_last = 0;
};

/// Port of `AatMap`.
struct AatMap {
    std::vector<std::vector<RangeFlags>> chain_flags;
    /// Remaining allowance for this compilation; see `BUDGET_AAT_MAP`.
    int64_t budget = 1 << 24;
};

/// Port of `budget_spend`: charges `cost * mult` and reports whether the budget
/// stayed non-negative.
inline bool budget_spend(int64_t& budget, int64_t cost, int64_t mult) {
    budget -= cost * mult;
    return budget >= 0;
}

/// Port of `FeatureInfo`.
struct FeatureInfo {
    uint16_t kind = 0;
    uint16_t setting = 0;
    bool is_exclusive = false;
    size_t seq = 0;
};

/// Port of `FeatureRange`.
struct FeatureRange {
    FeatureInfo info;
    uint32_t start = 0;
    uint32_t end = 0;
};

/// Port of `FeatureEvent`.
struct FeatureEvent {
    size_t index = 0;
    bool start = false;
    /// Order of addition, which breaks ties between otherwise equal events.
    size_t seq = 0;
    FeatureInfo feature;
};

/// Port of `AatMapBuilder`.
struct AatMapBuilder {
    std::optional<Language> language;
    std::vector<FeatureInfo> current_features;
    std::vector<FeatureRange> features;
    size_t range_first;
    size_t range_last;

    /// Port of `AatMapBuilder::default`.
    AatMapBuilder()
        : range_first(size_t(Feature::GLOBAL_START)), range_last(size_t(Feature::GLOBAL_END)) {}

    /// Port of `AatMapBuilder::new`.
    explicit AatMapBuilder(std::optional<Language> lang) : language(std::move(lang)) {}

    /// Port of `AatMapBuilder::add_feature`.
    void add_feature(const AatData& aat, const Feature& feature);

    /// Port of `AatMapBuilder::compile`.
    ///
    /// Rust calls `morx::compile_flags` directly; the port takes it as a
    /// callback because `morx` is a separate translation unit.
    void compile(const AatData& aat, AatMap& m,
                 const std::function<void(const FeatureInfo&)>& compile_flags);
};

} // namespace harfrust::aat
