// Port of harfrust-0.16.1/src/aat/map.rs
//
// An AAT "map" is what a shaping plan needs from the font's AAT data: for each
// chain, the flag ranges its subtables apply over. Building it turns the caller's
// OpenType feature requests into Apple feature/selector pairs, then walks the
// feature ranges as start/end events so each text range gets exactly the flags
// that are active over it.
//
// The budget is HarfBuzz's: both inputs are unbounded (chains from the font,
// ranges from the caller), so compilation degrades to "the last compiled range
// extends to the end" rather than running away.

#include "aat/map.hpp"

#include <algorithm>

#include "aat/layout.hpp"
#include "aat/mod.hpp"
#include "feature.hpp"
#include "language.hpp"
#include "tag.hpp"

namespace harfrust::aat {

namespace {

using layout::FEATURE_NONE;
using layout::FeatureMapping;
using layout::feature_mappings;

/// Port of `Ord for FeatureInfo`: kind, then (for non-exclusive features) the
/// setting with the low bit masked off, then reverse sequence.
int compare_feature_info(const FeatureInfo& a, const FeatureInfo& b) {
    if (a.kind != b.kind) return a.kind < b.kind ? -1 : 1;
    if (!a.is_exclusive && (a.setting & ~uint16_t(1)) != (b.setting & ~uint16_t(1))) {
        return a.setting < b.setting ? -1 : 1;
    }
    // `other.seq.cmp(&self.seq)`, i.e. descending.
    if (b.seq != a.seq) return b.seq < a.seq ? -1 : 1;
    return 0;
}

/// Port of `Ord for FeatureEvent`: index, then start-before-end, then sequence.
int compare_feature_event(const FeatureEvent& a, const FeatureEvent& b) {
    if (a.index != b.index) return a.index < b.index ? -1 : 1;
    if (a.start != b.start) return a.start ? -1 : 1;
    if (a.seq != b.seq) return a.seq < b.seq ? -1 : 1;
    return 0;
}

} // namespace

void AatMapBuilder::add_feature(const AatData& aat, const Feature& feature) {
    if (!aat.feat().has_value()) return;

    const auto& feat_table = *aat.feat();

    if (feature.tag.value == tag_from_bytes('a', 'a', 'l', 't').value) {
        const auto alternatives = feat_table.find(layout::FEATURE_TYPE_CHARACTER_ALTERNATIVES);
        const bool exposes_feature =
            alternatives.has_value() && alternatives->n_settings != 0;
        if (!exposes_feature) return;

        // AAT selectors are 16-bit; a larger value cannot match any chain.
        if (feature.value > 0xFFFF) return;

        FeatureRange range;
        range.start = feature.start;
        range.end = feature.end;
        range.info.kind = layout::FEATURE_TYPE_CHARACTER_ALTERNATIVES;
        range.info.setting = uint16_t(feature.value);
        range.info.is_exclusive = true;
        range.info.seq = features.size();
        features.push_back(range);
    }

    // Binary search the mapping table by OpenType tag.
    size_t lo = 0;
    size_t hi = feature_mappings.size();
    const FeatureMapping* mapping = nullptr;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (feature_mappings[mid].ot_feature_tag.value < feature.tag.value) {
            lo = mid + 1;
        } else if (feature_mappings[mid].ot_feature_tag.value > feature.tag.value) {
            hi = mid;
        } else {
            mapping = &feature_mappings[mid];
            break;
        }
    }
    if (mapping == nullptr) return;

    std::optional<read_fonts::tables::feat::FeatureName> feature_name =
        feat_table.find(mapping->aat_feature_type);

    const bool has_settings = feature_name.has_value() && feature_name->n_settings != 0;
    if (!has_settings) {
        // `compile_flags` falls back to the deprecated small-caps type, so check
        // for that possibility too.
        // https://github.com/harfbuzz/harfbuzz/issues/2307
        if (mapping->aat_feature_type == layout::FEATURE_TYPE_LOWER_CASE &&
            mapping->selector_to_enable == layout::FEATURE_SELECTOR_LOWER_CASE_SMALL_CAPS) {
            feature_name = feat_table.find(layout::FEATURE_TYPE_LETTER_CASE);
        }
    }

    if (feature_name.has_value() && feature_name->n_settings != 0) {
        FeatureRange range;
        range.start = feature.start;
        range.end = feature.end;
        range.info.kind = mapping->aat_feature_type;
        range.info.setting = feature.value != 0 ? mapping->selector_to_enable
                                                : mapping->selector_to_disable;
        range.info.is_exclusive = feature_name->is_exclusive();
        range.info.seq = features.size();
        features.push_back(range);
    }
}

void AatMapBuilder::compile(const AatData& aat, AatMap& m,
                            const std::function<void(const FeatureInfo&)>& compile_flags) {
    // Upstream passes `aat` down to `morx::compile_flags(aat, self, m)`. The C++
    // caller closes over the same `AatData` in the callback, so the parameter is
    // kept for signature parity with Rust and otherwise unused here.
    (void)aat;
    std::vector<FeatureEvent> feature_events;
    for (const FeatureRange& feature : features) {
        if (feature.start == feature.end) continue;
        feature_events.push_back(
            FeatureEvent{size_t(feature.start), true, feature_events.size(), feature.info});
        feature_events.push_back(
            FeatureEvent{size_t(feature.end), false, feature_events.size(), feature.info});
    }

    std::sort(feature_events.begin(), feature_events.end(),
              [](const FeatureEvent& a, const FeatureEvent& b) {
                  return compare_feature_event(a, b) < 0;
              });

    // A strategic final event, with a strictly higher seq so its deactivating
    // event can never match a real feature's.
    {
        FeatureInfo sentinel;
        sentinel.seq = features.size() + 1;
        feature_events.push_back(FeatureEvent{size_t(UINT32_MAX), false, feature_events.size(),
                                              sentinel});
    }

    std::vector<FeatureInfo> active_features;
    size_t last_index = 0;

    for (const FeatureEvent& event : feature_events) {
        if (event.index != last_index) {
            current_features = active_features;
            range_first = last_index;
            range_last = event.index - 1;

            if (!current_features.empty()) {
                std::sort(current_features.begin(), current_features.end(),
                          [](const FeatureInfo& a, const FeatureInfo& b) {
                              return compare_feature_info(a, b) < 0;
                          });

                size_t j = 0;
                for (size_t i = 1; i < current_features.size(); ++i) {
                    // Nonexclusive selectors come in even/odd pairs for on/off,
                    // so the low bit is masked out when looking for duplicates.
                    const bool non_exclusive =
                        !current_features[i].is_exclusive &&
                        (current_features[i].setting & ~uint16_t(1)) !=
                            (current_features[j].setting & ~uint16_t(1));
                    if (current_features[i].kind != current_features[j].kind || non_exclusive) {
                        ++j;
                        current_features[j] = current_features[i];
                    }
                }
                current_features.resize(j + 1);
            }

            compile_flags(FeatureInfo{});

            if (!budget_spend(m.budget, 1, int64_t(active_features.size()))) break;

            last_index = event.index;
        }

        if (event.start) {
            active_features.push_back(event.feature);
        } else {
            for (size_t i = 0; i < active_features.size(); ++i) {
                if (active_features[i].seq == event.feature.seq) {
                    active_features.erase(active_features.begin() + ptrdiff_t(i));
                    break;
                }
            }
        }
    }

    for (auto& chain_flags : m.chain_flags) {
        if (!chain_flags.empty()) chain_flags.back().cluster_last = Feature::GLOBAL_END;
    }
}

} // namespace harfrust::aat
