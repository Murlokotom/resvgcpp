// Port of harfrust-0.16.1/src/ot/mod.rs and read-fonts' layout/script.rs,
// reduced to the script/language/feature selection the shaper needs.

#include "ot/mod.hpp"

#include <algorithm>

namespace harfrust::ot {

namespace {

/// Record tags are sorted by the spec, so the searches are binary. The port
/// keeps that assumption explicit rather than calling `std::lower_bound` on a
/// possibly unsorted list: a font with an unsorted ScriptList would otherwise
/// silently pick a different script than HarfBuzz.
std::optional<uint16_t> index_for_tag_sorted(
    const std::vector<read_fonts::types::Tag>& tags, read_fonts::types::Tag tag) {
    size_t lo = 0;
    size_t hi = tags.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (tags[mid] < tag) {
            lo = mid + 1;
        } else if (tag < tags[mid]) {
            hi = mid;
        } else {
            return static_cast<uint16_t>(mid);
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<uint16_t> feature_index(const LayoutTable& table, read_fonts::types::Tag tag) {
    // Port of `LayoutTable::feature_index`: a linear scan, because the FeatureList
    // is sorted by tag but the reader does not rely on it (`feature_records` is
    // whatever the font lists).
    const auto& records = table.feature_records();
    for (size_t i = 0; i < records.size(); ++i) {
        if (records[i].tag == tag) return static_cast<uint16_t>(i);
    }
    return std::nullopt;
}

std::optional<SelectedScript> select_script(
    const LayoutTable& table, const std::vector<read_fonts::types::Tag>& script_tags) {
    // The caller's tags first, in order, then the fallbacks HarfBuzz tries:
    // `DFLT`, `dflt` (a common typo) and `latn` (old fonts put everything there).
    std::vector<read_fonts::types::Tag> tags;
    tags.reserve(table.script_records().size());
    for (const auto& rec : table.script_records()) tags.push_back(rec.tag);

    for (const auto& tag : script_tags) {
        if (auto index = index_for_tag_sorted(tags, tag)) {
            return SelectedScript{false, *index, tag};
        }
    }
    const read_fonts::types::Tag fallbacks[] = {
        read_fonts::types::Tag::new_tag("DFLT"),  // 'DFLT'
        read_fonts::types::Tag::new_tag("dflt"),  // 'dflt', a widespread typo
        read_fonts::types::Tag::new_tag("latn"),  // old fonts put Thai etc here
    };
    for (const auto& tag : fallbacks) {
        if (auto index = index_for_tag_sorted(tags, tag)) {
            return SelectedScript{true, *index, tag};
        }
    }
    return std::nullopt;
}

namespace {

/// The LangSysRecord tags of a script, in table order.
std::vector<read_fonts::types::Tag> lang_sys_tags(const LayoutTable& table, uint16_t script_index) {
    std::vector<read_fonts::types::Tag> out;
    const auto script = table.read_script(script_index);
    if (!script) return out;
    out.reserve(script->lang_sys_records.size());
    for (const auto& rec : script->lang_sys_records) out.push_back(rec.tag);
    return out;
}

} // namespace

std::optional<uint16_t> select_script_language(
    const LayoutTable& table, uint16_t script_index,
    const std::vector<read_fonts::types::Tag>& lang_tags) {
    const auto tags = lang_sys_tags(table, script_index);

    // Port of `select_script_language`: the caller's tags in order, then `dflt`.
    for (const auto& tag : lang_tags) {
        if (auto index = index_for_tag_sorted(tags, tag)) return *index;
    }
    if (auto index = index_for_tag_sorted(tags, read_fonts::types::Tag::new_tag("dflt"))) {
        return *index;
    }
    return std::nullopt;
}

std::optional<RequiredFeature> get_required_language_feature(const LayoutTable& table,
                                                             uint16_t script_index,
                                                             uint16_t lang_index) {
    // The LangSys readers in `LayoutTable` work by tag or default; a numeric
    // index needs the record itself, so the same walk is done here.
    const auto script = table.read_script(script_index);
    if (!script) return std::nullopt;
    if (lang_index >= script->lang_sys_records.size()) return std::nullopt;

    // Re-read the LangSys by its own tag, which the index identifies.
    const auto& record = script->lang_sys_records[lang_index];
    const auto lang = table.read_lang_sys(script_index, record.tag);
    if (!lang) return std::nullopt;
    if (lang->required_feature_index == 0xFFFF) return std::nullopt;

    const auto feature_tag = [&]() -> read_fonts::types::Tag {
        const auto& features = table.feature_records();
        if (lang->required_feature_index < features.size()) {
            return features[lang->required_feature_index].tag;
        }
        return read_fonts::types::Tag{};
    }();

    return RequiredFeature{lang->required_feature_index, feature_tag};
}

std::vector<LanguageFeature> language_features(const LayoutTable& table, uint16_t script_index,
                                               std::optional<uint16_t> lang_index) {
    std::vector<LanguageFeature> out;

    std::optional<LangSys> lang;
    if (lang_index) {
        const auto script = table.read_script(script_index);
        if (!script) return out;
        if (*lang_index >= script->lang_sys_records.size()) return out;
        lang = table.read_lang_sys(script_index, script->lang_sys_records[*lang_index].tag);
    } else {
        lang = table.read_lang_sys(script_index, read_fonts::types::Tag{});
    }
    if (!lang) return out;

    const auto& features = table.feature_records();
    out.reserve(lang->feature_indices.size());
    for (uint16_t index : lang->feature_indices) {
        if (index >= features.size()) continue;
        out.push_back(LanguageFeature{index, features[index].tag});
    }
    return out;
}

} // namespace harfrust::ot

namespace harfrust::ot {

std::optional<uint16_t> language_feature_index(const LayoutTable& table, uint16_t script_index,
                                               std::optional<uint16_t> lang_index,
                                               read_fonts::types::Tag tag) {
    for (const LanguageFeature& feature : language_features(table, script_index, lang_index)) {
        if (feature.tag.value == tag.value) return feature.index;
    }
    return std::nullopt;
}

} // namespace harfrust::ot
