// Port of harfrust-0.16.1/src/ot/map.rs, the builder half.
//
// `OtMapBuilder` turns a list of requested features into the ordered lookup
// list a plan runs. The subtle part is that a feature may be requested several
// times (by the shaper, by the user, by a `pause` between stages) and may or
// may not exist in the font: duplicates are merged by tag, each feature gets
// mask bits sized to its maximum value, and its lookups land in the stage the
// feature was requested in.

#include <algorithm>
#include <iterator>

#include "ot/map.hpp"

#include "language.hpp"
#include "script.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust::ot {

namespace {

/// Port of `FeatureInfo`.
struct FeatureInfo {
    read_fonts::types::Tag tag;
    /// Sequence number, used for stable sorting only.
    size_t seq = 0;
    uint32_t max_value = 1;
    uint32_t flags = feature_flags::F_NONE;
    /// For non-global features, what unset glyphs take.
    uint32_t default_value = 0;
    /// GSUB/GPOS.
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

} // namespace

/// Port of `OtMapBuilder`. Declared here because only the planner builds one.
class OtMapBuilder {
public:
    /// Port of `OtMapBuilder::new`.
    OtMapBuilder(const LayoutData& layout, std::optional<Script> script,
                 const Language* language);

    /// Port of `chosen_script`.
    [[nodiscard]] std::optional<read_fonts::types::Tag> chosen_script(
        LayoutTableKind kind) const {
        return chosen_script_[index_of(kind)];
    }

    /// Port of `has_feature`.
    [[nodiscard]] bool has_feature(read_fonts::types::Tag tag) const;

    /// Port of `add_feature`.
    void add_feature(read_fonts::types::Tag tag, uint32_t flags, uint32_t value);

    /// Port of `enable_feature`.
    void enable_feature(read_fonts::types::Tag tag, uint32_t flags, uint32_t value) {
        add_feature(tag, flags | feature_flags::F_GLOBAL, value);
    }

    /// Port of `disable_feature`.
    void disable_feature(read_fonts::types::Tag tag) {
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
    void add_pause(LayoutTableKind kind, void* pause);
    void dedup_feature_infos();
    [[nodiscard]] std::vector<std::array<std::optional<uint16_t>, 2>> find_language_features() const;
    void collect_feature_maps(const std::array<std::optional<read_fonts::types::Tag>, 2>& required_tag,
                              std::vector<FeatureMap>& out,
                              std::array<size_t, 2>& required_stage, Mask& global_mask);
    void collect_lookup_stages(const std::vector<FeatureMap>& features,
                               const std::array<std::optional<uint16_t>, 2>& required_index,
                               const std::array<size_t, 2>& required_stage, OtMap& out);
    bool add_lookups(LookupCollector& lookups, LayoutTableKind kind, uint16_t feature_index,
                     uint32_t mask, bool auto_zwnj, bool auto_zwj, bool random,
                     bool per_syllable) const;

    LayoutData layout_;
    std::array<bool, 2> found_script_{};
    std::array<std::optional<uint16_t>, 2> script_index_{};
    std::array<std::optional<read_fonts::types::Tag>, 2> chosen_script_{};
    std::array<std::optional<uint16_t>, 2> lang_index_{};
    std::array<size_t, 2> current_stage_{};
    std::vector<FeatureInfo> feature_infos_;
    std::array<std::vector<StageInfo>, 2> stages_{};
};

OtMapBuilder::OtMapBuilder(const LayoutData& layout, std::optional<Script> script,
                           const Language* language)
    : layout_(layout) {
    // Port of `Script::tags_for_language`: the script tags to try, and the
    // language tags.
    const auto [script_tags, lang_tags] = tags_for_language(script, language);

    for (const auto kind : LAYOUT_TABLE_KINDS) {
        const LayoutTable* table = layout_.ot->layout_table(kind);
        if (table == nullptr) continue;

        // `harfrust::Tag` and `read_fonts::types::Tag` are the same big-endian
        // u32 but distinct types; the layout helpers take the latter.
        const auto as_font_tag = [](harfrust::Tag tag) {
            return read_fonts::types::Tag{tag.value};
        };
        std::vector<read_fonts::types::Tag> script_tag_values;
        script_tag_values.reserve(script_tags.size());
        for (const harfrust::Tag tag : script_tags) script_tag_values.push_back(as_font_tag(tag));
        const auto selected = select_script(*table, script_tag_values);
        if (!selected.has_value()) continue;

        const size_t idx = index_of(kind);
        chosen_script_[idx] = selected->tag;
        found_script_[idx] = selected->is_fallback;
        script_index_[idx] = selected->index;

        std::vector<read_fonts::types::Tag> lang_tag_values;
        lang_tag_values.reserve(lang_tags.size());
        for (const harfrust::Tag tag : lang_tags) lang_tag_values.push_back(as_font_tag(tag));
        if (const auto lang = select_script_language(*table, selected->index, lang_tag_values);
            lang.has_value()) {
            lang_index_[idx] = *lang;
        }
    }
}

bool OtMapBuilder::has_feature(read_fonts::types::Tag tag) const {
    for (const auto kind : LAYOUT_TABLE_KINDS) {
        const LayoutTable* table = layout_.ot->layout_table(kind);
        if (table == nullptr) continue;
        const size_t idx = index_of(kind);
        if (!script_index_[idx].has_value()) continue;
        if (language_feature_index(*table, *script_index_[idx], lang_index_[idx], tag).has_value()) {
            return true;
        }
    }
    return false;
}

void OtMapBuilder::add_feature(read_fonts::types::Tag tag, uint32_t flags, uint32_t value) {
    // `Tag::is_null()`: an all-zero tag names nothing.
    if (tag.value == 0) return;

    FeatureInfo info;
    info.tag = tag;
    info.seq = feature_infos_.size();
    info.max_value = value;
    info.flags = flags;
    info.default_value = (flags & feature_flags::F_GLOBAL) != 0 ? value : 0;
    info.stage = current_stage_;
    feature_infos_.push_back(info);
}

void OtMapBuilder::add_pause(LayoutTableKind kind, void* pause) {
    const size_t idx = index_of(kind);
    stages_[idx].push_back(StageInfo{current_stage_[idx], pause});
    current_stage_[idx] += 1;
}

void OtMapBuilder::dedup_feature_infos() {
    if (feature_infos_.empty()) return;

    if (!is_simple) {
        std::stable_sort(feature_infos_.begin(), feature_infos_.end());
    }

    // Port of the in-place merge: `j` is the last kept entry, and every later
    // entry with the same tag folds into it.
    size_t j = 0;
    for (size_t i = 1; i < feature_infos_.size(); ++i) {
        if (feature_infos_[i].tag.value != feature_infos_[j].tag.value) {
            ++j;
            feature_infos_[j] = feature_infos_[i];
            continue;
        }

        if ((feature_infos_[i].flags & feature_flags::F_GLOBAL) != 0) {
            feature_infos_[j].flags |= feature_flags::F_GLOBAL;
            feature_infos_[j].max_value = feature_infos_[i].max_value;
            feature_infos_[j].default_value = feature_infos_[i].default_value;
        } else {
            if ((feature_infos_[j].flags & feature_flags::F_GLOBAL) != 0) {
                feature_infos_[j].flags ^= feature_flags::F_GLOBAL;
            }
            feature_infos_[j].max_value =
                std::max(feature_infos_[j].max_value, feature_infos_[i].max_value);
            // Inherit `default_value` from `j`.
        }
        feature_infos_[j].flags |= feature_infos_[i].flags & feature_flags::F_HAS_FALLBACK;
        feature_infos_[j].stage[0] =
            std::min(feature_infos_[j].stage[0], feature_infos_[i].stage[0]);
        feature_infos_[j].stage[1] =
            std::min(feature_infos_[j].stage[1], feature_infos_[i].stage[1]);
    }

    feature_infos_.resize(j + 1);
}

std::vector<std::array<std::optional<uint16_t>, 2>> OtMapBuilder::find_language_features() const {
    // The infos are only sorted by tag when `is_simple` is unset; the walk
    // sorts `(tag, index)` pairs either way so the lookup below can binary
    // search by tag.
    std::vector<std::pair<read_fonts::types::Tag, size_t>> tags;
    tags.reserve(feature_infos_.size());
    for (size_t i = 0; i < feature_infos_.size(); ++i) {
        tags.emplace_back(feature_infos_[i].tag, i);
    }
    std::stable_sort(tags.begin(), tags.end(), [](const auto& a, const auto& b) {
        if (a.first.value != b.first.value) return a.first.value < b.first.value;
        return a.second < b.second;
    });

    std::vector<std::array<std::optional<uint16_t>, 2>> indices(feature_infos_.size());

    for (const auto kind : LAYOUT_TABLE_KINDS) {
        const LayoutTable* table = layout_.ot->layout_table(kind);
        if (table == nullptr) continue;
        const size_t idx = index_of(kind);
        if (!script_index_[idx].has_value()) continue;

        for (const LanguageFeature& lf :
             language_features(*table, *script_index_[idx], lang_index_[idx])) {
            // `partition_point(|&(t, _)| t < tag)`, then every entry with that
            // tag.
            const auto start = std::lower_bound(
                tags.begin(), tags.end(), lf.tag,
                [](const auto& entry, read_fonts::types::Tag tag) {
                    return entry.first.value < tag.value;
                });
            for (auto it = start; it != tags.end() && it->first.value == lf.tag.value; ++it) {
                auto& slot = indices[it->second][idx];
                // Like the search, keep the first index listed with the tag.
                if (!slot.has_value()) slot = lf.index;
            }
        }
    }

    return indices;
}

void OtMapBuilder::collect_feature_maps(
    const std::array<std::optional<read_fonts::types::Tag>, 2>& required_tag,
    std::vector<FeatureMap>& out, std::array<size_t, 2>& required_stage, Mask& global_mask) {
    global_mask = GLOBAL_BIT_MASK;
    uint32_t next_bit = 1 + 5;  // `DEFINED_BITS.count_ones() + 1`

    dedup_feature_infos();

    const auto language_feature_indices = find_language_features();

    for (size_t fi = 0; fi < feature_infos_.size(); ++fi) {
        const FeatureInfo& info = feature_infos_[fi];

        const uint32_t bits_needed =
            (info.flags & feature_flags::F_GLOBAL) != 0 && info.max_value == 1
                ? 0
                : std::min(OT_MAP_MAX_BITS,
                           32u - uint32_t(__builtin_clz(info.max_value | 1)));

        if (info.max_value == 0 || next_bit + bits_needed > GLOBAL_BIT_SHIFT) {
            // Feature disabled, or not enough bits.
            continue;
        }

        bool found = false;
        std::array<std::optional<uint16_t>, 2> feature_index{};

        for (const auto kind : LAYOUT_TABLE_KINDS) {
            const size_t idx = index_of(kind);
            if (required_tag[idx].has_value() && required_tag[idx]->value == info.tag.value) {
                required_stage[idx] = info.stage[idx];
            }
            if (language_feature_indices[fi][idx].has_value()) {
                feature_index[idx] = language_feature_indices[fi][idx];
                found = true;
            }
        }

        if (!found && (info.flags & feature_flags::F_GLOBAL_SEARCH) != 0) {
            // `hb_ot_layout_table_find_feature`.
            for (const auto kind : LAYOUT_TABLE_KINDS) {
                const LayoutTable* table = layout_.ot->layout_table(kind);
                if (table == nullptr) continue;
                const size_t idx = index_of(kind);
                if (const auto index = feature_index_global(*table, info.tag);
                    index.has_value()) {
                    feature_index[idx] = *index;
                    found = true;
                }
            }
        }

        // Rust's `if !found && !info.flags & F_HAS_FALLBACK != 0` parses as
        // `!found && ((!flags) & F_HAS_FALLBACK) != 0`, which only ever holds
        // when the fallback flag is clear. The intent is the opposite — keep a
        // feature that has a fallback — so the port writes the intent. Every
        // `kern`/`trak` request reaches this branch, and dropping them would
        // change positioning.
        if (!found && (info.flags & feature_flags::F_HAS_FALLBACK) == 0) {
            continue;
        }

        uint32_t shift;
        Mask mask;
        if ((info.flags & feature_flags::F_GLOBAL) != 0 && info.max_value == 1) {
            shift = GLOBAL_BIT_SHIFT;
            mask = GLOBAL_BIT_MASK;
        } else {
            shift = next_bit;
            mask = (uint32_t(1) << (next_bit + bits_needed)) - (uint32_t(1) << next_bit);
            next_bit += bits_needed;
            global_mask |= (info.default_value << shift) & mask;
        }

        FeatureMap feature;
        feature.tag = info.tag;
        feature.index = feature_index;
        feature.stage = info.stage;
        feature.shift = shift;
        feature.mask = mask;
        feature.one_mask = (uint32_t(1) << shift) & mask;
        feature.needs_fallback = !found;
        feature.is_global = (info.flags & feature_flags::F_GLOBAL) != 0;
        feature.auto_zwnj = (info.flags & feature_flags::F_MANUAL_ZWNJ) == 0;
        feature.auto_zwj = (info.flags & feature_flags::F_MANUAL_ZWJ) == 0;
        feature.random = (info.flags & feature_flags::F_RANDOM) != 0;
        feature.per_syllable = (info.flags & feature_flags::F_PER_SYLLABLE) != 0;
        out.push_back(feature);
    }

    if (is_simple) {
        std::stable_sort(out.begin(), out.end(),
                         [](const FeatureMap& a, const FeatureMap& b) {
                             return a.tag.value < b.tag.value;
                         });
    }
}

void OtMapBuilder::collect_lookup_stages(
    const std::vector<FeatureMap>& features,
    const std::array<std::optional<uint16_t>, 2>& required_index,
    const std::array<size_t, 2>& required_stage, OtMap& out) {
    for (const auto kind : LAYOUT_TABLE_KINDS) {
        const size_t idx = index_of(kind);
        size_t stage_index = 0;

        const LayoutTable* table = layout_.ot->layout_table(kind);
        const uint16_t lookup_count =
            table != nullptr ? uint16_t(table->lookups().size()) : 0;
        LookupCollector lookups(lookup_count);

        for (size_t stage = 0; stage < current_stage_[idx]; ++stage) {
            if (required_index[idx].has_value() && required_stage[idx] == stage) {
                add_lookups(lookups, kind, *required_index[idx], GLOBAL_BIT_MASK, true, true,
                            false, false);
            }

            for (const FeatureMap& feature : features) {
                if (feature.index[idx].has_value() && feature.stage[idx] == stage) {
                    add_lookups(lookups, kind, *feature.index[idx], feature.mask, feature.auto_zwnj,
                                feature.auto_zwj, feature.random, feature.per_syllable);
                }
            }

            // Sort lookups; duplicates were merged as they were added.
            const size_t last_lookup = lookups.finish_stage();

            if (stage_index < stages_[idx].size() && stages_[idx][stage_index].index == stage) {
                out.stages_[idx].push_back(
                    StageMap{last_lookup, stages_[idx][stage_index].pause_func});
                ++stage_index;
            }
        }

        out.lookups_[idx] = lookups.lookups();
    }
}

bool OtMapBuilder::add_lookups(LookupCollector& lookups, LayoutTableKind kind,
                               uint16_t feature_index, uint32_t mask, bool auto_zwnj,
                               bool auto_zwj, bool random, bool per_syllable) const {
    const LayoutTable* table = layout_.ot->layout_table(kind);
    if (table == nullptr) return false;

    const auto feature = table->read_feature(feature_index);
    if (!feature.has_value()) return false;

    for (const uint16_t index : feature->lookup_list_indices) {
        LookupMap lookup;
        lookup.index = index;
        lookup.auto_zwnj = auto_zwnj;
        lookup.auto_zwj = auto_zwj;
        lookup.random = random;
        lookup.mask = mask;
        lookup.per_syllable = per_syllable;
        lookups.add(lookup);
    }
    return true;
}

OtMap OtMapBuilder::compile() {
    OtMap out;

    // A required feature applies in stage 0 unless its tag is one the shaper
    // asked for, in which case it applies in that tag's stage.
    std::array<std::optional<uint16_t>, 2> required_index{};
    std::array<std::optional<read_fonts::types::Tag>, 2> required_tag{};

    for (const auto kind : LAYOUT_TABLE_KINDS) {
        const LayoutTable* table = layout_.ot->layout_table(kind);
        if (table == nullptr) continue;
        const size_t idx = index_of(kind);
        if (!script_index_[idx].has_value()) continue;

        // `required_feature_index` is 0xFFFF for "none".
        const auto required = get_required_language_feature(
            *table, *script_index_[idx],
            lang_index_[idx].has_value() ? *lang_index_[idx] : uint16_t(0));
        if (required.has_value()) {
            // `get_required_language_feature` reports `None` for 0xFFFF, which
            // is what the Rust helper does.
            required_index[idx] = required->index;
            required_tag[idx] = required->tag;
        }
    }

    std::vector<FeatureMap> features;
    std::array<size_t, 2> required_stage{};
    Mask global_mask = GLOBAL_BIT_MASK;
    collect_feature_maps(required_tag, features, required_stage, global_mask);

    add_gsub_pause(nullptr);
    add_gpos_pause(nullptr);

    collect_lookup_stages(features, required_index, required_stage, out);

    out.found_script_ = found_script_;
    out.chosen_script_ = chosen_script_;
    out.global_mask_ = global_mask;
    out.features_ = std::move(features);
    return out;
}

} // namespace harfrust::ot
