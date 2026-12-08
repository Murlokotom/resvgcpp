// Port of harfrust-0.16.1/src/ot/map.rs (the lookup collector).

#include "ot/map.hpp"

#include <algorithm>

namespace harfrust::ot {

namespace {

/// Port of `binary_search_by_key(&tag, |f| f.tag)`: the index of the feature
/// with `tag`, or nothing. The vector is sorted whenever a plan asks, so a
/// linear fallback is not needed.
std::optional<size_t> find_feature(const std::vector<FeatureMap>& features,
                                  read_fonts::types::Tag tag) {
    size_t lo = 0;
    size_t hi = features.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const auto& mid_tag = features[mid].tag;
        if (mid_tag.value < tag.value) {
            lo = mid + 1;
        } else if (mid_tag.value > tag.value) {
            hi = mid;
        } else {
            return mid;
        }
    }
    return std::nullopt;
}

} // namespace

std::pair<Mask, uint32_t> OtMap::get_mask(read_fonts::types::Tag tag) const {
    const auto idx = find_feature(features_, tag);
    if (!idx.has_value()) return {0, 0};
    return {features_[*idx].mask, features_[*idx].shift};
}

Mask OtMap::get_1_mask(read_fonts::types::Tag tag) const {
    const auto idx = find_feature(features_, tag);
    return idx.has_value() ? features_[*idx].one_mask : 0;
}

bool OtMap::is_global(read_fonts::types::Tag tag) const {
    const auto idx = find_feature(features_, tag);
    return idx.has_value() && features_[*idx].is_global;
}

bool OtMap::needs_fallback(read_fonts::types::Tag tag) const {
    const auto idx = find_feature(features_, tag);
    return idx.has_value() && features_[*idx].needs_fallback;
}

std::optional<uint16_t> OtMap::get_feature_index(LayoutTableKind kind,
                                                 read_fonts::types::Tag tag) const {
    const auto idx = find_feature(features_, tag);
    if (!idx.has_value()) return std::nullopt;
    return features_[*idx].index[index_of(kind)];
}

std::optional<size_t> OtMap::get_feature_stage(LayoutTableKind kind,
                                               read_fonts::types::Tag tag) const {
    const auto idx = find_feature(features_, tag);
    if (!idx.has_value()) return std::nullopt;
    return features_[*idx].stage[index_of(kind)];
}

std::pair<size_t, size_t> OtMap::stage_lookup_range(LayoutTableKind kind, size_t stage) const {
    const auto& stages = stages_[index_of(kind)];
    const auto& lookups = lookups_[index_of(kind)];

    // Port of the `checked_sub(1).map_or(0, ..)` pair: stage 0 starts at 0, and
    // a stage past the end runs to the end of the list.
    const size_t start = stage == 0 ? 0 : (stage - 1 < stages.size() ? stages[stage - 1].last_lookup
                                                                    : lookups.size());
    const size_t end = stage < stages.size() ? stages[stage].last_lookup : lookups.size();
    return {start, end};
}

LookupCollector::LookupCollector(uint16_t lookup_count) {
    merged_.assign(lookup_count, MergedLookup{});
}

void LookupCollector::add(const LookupMap& lookup) {
    if (lookup.index >= merged_.size()) return; // the table has no such lookup
    MergedLookup& merged = merged_[lookup.index];

    // A merge target only exists if this stage already claimed the lookup.
    const bool in_this_stage =
        merged.position != SIZE_MAX && merged.position >= stage_start_ &&
        merged.position < lookups_.size();

    if (in_this_stage) {
        // Keep the reference that sorts first, as sorting the stage and merging
        // adjacent duplicates would; then union the masks and intersect flags.
        if (lookup < lookups_[merged.position]) lookups_[merged.position] = lookup;
        merged.mask |= lookup.mask;
        merged.auto_zwnj = merged.auto_zwnj && lookup.auto_zwnj;
        merged.auto_zwj = merged.auto_zwj && lookup.auto_zwj;
        return;
    }

    merged = MergedLookup{lookups_.size(), lookup.mask, lookup.auto_zwnj, lookup.auto_zwj};
    lookups_.push_back(lookup);
}

size_t LookupCollector::finish_stage() {
    for (size_t i = stage_start_; i < lookups_.size(); ++i) {
        const MergedLookup& merged = merged_[lookups_[i].index];
        lookups_[i].mask = merged.mask;
        lookups_[i].auto_zwnj = merged.auto_zwnj;
        lookups_[i].auto_zwj = merged.auto_zwj;
    }

    std::stable_sort(lookups_.begin() + static_cast<std::ptrdiff_t>(stage_start_), lookups_.end(),
                     [](const LookupMap& a, const LookupMap& b) { return a < b; });

    stage_start_ = lookups_.size();
    return stage_start_;
}

} // namespace harfrust::ot
