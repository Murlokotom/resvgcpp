// Port of harfrust-0.16.1/src/ot/map.rs (the lookup collector).

#include "ot/map.hpp"

#include <algorithm>

namespace harfrust::ot {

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
