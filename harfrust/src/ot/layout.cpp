// Port of read-fonts 0.47.0/src/tables/layout.rs (+ generated_layout.rs),
// reduced to the readers `harfrust` uses.

#include "ot/layout.hpp"

#include "buffer.hpp"
#include "buffer_glyph.hpp"

namespace harfrust::ot {

namespace {

/// Bounds-checked big-endian readers. Every accessor goes through one of these,
/// so a truncated table yields `nullopt` rather than reading past the end; that
/// matches read-fonts, whose `FontRead` validates offsets on read.
std::optional<uint16_t> u16_at(std::span<const uint8_t> d, size_t at) {
    if (at > d.size() || 2 > d.size() - at) return std::nullopt;
    return uint16_t((uint32_t(d[at]) << 8) | uint32_t(d[at + 1]));
}

read_fonts::types::Tag tag_at(std::span<const uint8_t> d, size_t at) {
    if (at > d.size() || 4 > d.size() - at) return read_fonts::types::Tag{};
    return read_fonts::types::Tag{(uint32_t(d[at]) << 24) | (uint32_t(d[at + 1]) << 16) |
                                  (uint32_t(d[at + 2]) << 8) | uint32_t(d[at + 3])};
}

std::optional<std::span<const uint8_t>> slice_at(std::span<const uint8_t> d, size_t at) {
    if (at > d.size()) return std::nullopt;
    return d.subspan(at);
}

} // namespace

LayoutTable LayoutTable::new_(std::span<const uint8_t> data) {
    LayoutTable out;
    out.data_ = data;

    // Header: majorVersion(2) minorVersion(2) scriptListOffset(2)
    //         featureListOffset(2) lookupListOffset(2).
    const auto major = u16_at(data, 0);
    const auto minor = u16_at(data, 2);
    const auto script_off = u16_at(data, 4);
    const auto feature_off = u16_at(data, 6);
    const auto lookup_off = u16_at(data, 8);
    if (!major || !minor || !script_off || !feature_off || !lookup_off) return out;

    out.major_ = *major;
    out.minor_ = *minor;
    out.script_list_at_ = *script_off;
    out.feature_list_at_ = *feature_off;
    out.lookup_list_at_ = *lookup_off;

    // ScriptList: scriptCount(2) then scriptCount * ScriptRecord(6).
    if (const auto count = u16_at(data, out.script_list_at_)) {
        const size_t base = out.script_list_at_ + 2;
        out.scripts_.reserve(*count);
        for (uint16_t i = 0; i < *count; ++i) {
            const size_t rec = base + size_t(i) * 6;
            const auto offset = u16_at(data, rec + 4);
            if (!offset) return out;
            out.scripts_.push_back(ScriptRecord{tag_at(data, rec), *offset});
        }
    } else {
        return out;
    }

    // FeatureList: featureCount(2) then featureCount * FeatureRecord(6).
    if (const auto count = u16_at(data, out.feature_list_at_)) {
        const size_t base = out.feature_list_at_ + 2;
        out.features_.reserve(*count);
        for (uint16_t i = 0; i < *count; ++i) {
            const size_t rec = base + size_t(i) * 6;
            const auto offset = u16_at(data, rec + 4);
            if (!offset) return out;
            out.features_.push_back(FeatureRecord{tag_at(data, rec), *offset});
        }
    } else {
        return out;
    }

    // LookupList: lookupCount(2) then lookupCount * Offset16, each pointing at
    // a Lookup with its own subtable offsets.
    if (const auto count = u16_at(data, out.lookup_list_at_)) {
        const size_t base = out.lookup_list_at_ + 2;
        out.lookups_.reserve(*count);
        for (uint16_t i = 0; i < *count; ++i) {
            const auto rel = u16_at(data, base + size_t(i) * 2);
            if (!rel) return out;
            const size_t lu = out.lookup_list_at_ + *rel;

            const auto type = u16_at(data, lu);
            const auto flag = u16_at(data, lu + 2);
            const auto sub_count = u16_at(data, lu + 4);
            if (!type || !flag || !sub_count) return out;

            Lookup lookup;
            lookup.lookup_type = *type;
            lookup.flag.bits = *flag;
            // The subtable offsets are relative to the Lookup, so record where
            // it starts: the lookup builders slice the table from there.
            lookup.offset = lu;

            const size_t subs = lu + 6;
            lookup.subtable_offsets.reserve(*sub_count);
            for (uint16_t s = 0; s < *sub_count; ++s) {
                const auto sub = u16_at(data, subs + size_t(s) * 2);
                if (!sub) return out;
                lookup.subtable_offsets.push_back(*sub);
            }

            // `markFilteringSet` follows the subtable offsets when the flag is
            // set; without the flag the field is absent, not zero.
            if (lookup.flag.contains(LookupFlag::USE_MARK_FILTERING_SET)) {
                if (const auto set = u16_at(data, subs + size_t(*sub_count) * 2)) {
                    lookup.mark_filtering_set = *set;
                }
            }

            out.lookups_.push_back(std::move(lookup));
        }
    } else {
        return out;
    }

    out.valid_ = true;
    return out;
}

std::optional<size_t> LayoutTable::find_script_index(read_fonts::types::Tag tag) const {
    for (size_t i = 0; i < scripts_.size(); ++i) {
        if (scripts_[i].tag == tag) return i;
    }
    return std::nullopt;
}

std::optional<ScriptTable> LayoutTable::read_script(size_t index) const {
    if (index >= scripts_.size()) return std::nullopt;
    const size_t at = script_list_at_ + scripts_[index].offset;

    // Script: defaultLangSysOffset(2) langSysCount(2) then LangSysRecords(6).
    const auto default_off = u16_at(data_, at);
    const auto count = u16_at(data_, at + 2);
    if (!default_off || !count) return std::nullopt;

    ScriptTable script;
    script.default_lang_sys_offset = *default_off;
    script.lang_sys_records.reserve(*count);
    for (uint16_t i = 0; i < *count; ++i) {
        const size_t rec = at + 4 + size_t(i) * 6;
        const auto offset = u16_at(data_, rec + 4);
        if (!offset) return std::nullopt;
        script.lang_sys_records.push_back(LangSysRecord{tag_at(data_, rec), *offset});
    }
    return script;
}

std::optional<LangSys> LayoutTable::read_lang_sys(size_t script_index,
                                                  read_fonts::types::Tag tag) const {
    if (script_index >= scripts_.size()) return std::nullopt;
    const size_t script_at = script_list_at_ + scripts_[script_index].offset;

    const auto default_off = u16_at(data_, script_at);
    const auto lang_count = u16_at(data_, script_at + 2);
    if (!default_off || !lang_count) return std::nullopt;

    // The tag selects a LangSysRecord, or the default when it is zero; the
    // chosen offset is relative to the Script table, as the spec says.
    uint16_t offset = 0;
    if (tag.value == 0) {
        if (*default_off == 0) return std::nullopt;
        offset = *default_off;
    } else {
        for (uint16_t i = 0; i < *lang_count; ++i) {
            const size_t rec = script_at + 4 + size_t(i) * 6;
            if (tag_at(data_, rec) == tag) {
                const auto record_off = u16_at(data_, rec + 4);
                if (!record_off) return std::nullopt;
                offset = *record_off;
                break;
            }
        }
        if (offset == 0) return std::nullopt;
    }

    const size_t at = script_at + offset;
    // LangSys: lookupOrder(2, reserved) requiredFeatureIndex(2)
    //          featureIndexCount(2) featureIndices(n * 2).
    const auto required = u16_at(data_, at + 2);
    const auto count = u16_at(data_, at + 4);
    if (!required || !count) return std::nullopt;

    LangSys lang;
    lang.required_feature_index = *required;
    lang.feature_indices.reserve(*count);
    for (uint16_t i = 0; i < *count; ++i) {
        const auto index = u16_at(data_, at + 6 + size_t(i) * 2);
        if (!index) return std::nullopt;
        lang.feature_indices.push_back(*index);
    }
    return lang;
}

std::optional<Feature> LayoutTable::read_feature(size_t index) const {
    if (index >= features_.size()) return std::nullopt;
    const size_t at = feature_list_at_ + features_[index].offset;

    // Feature: featureParamsOffset(2) lookupIndexCount(2) lookupListIndices(n*2).
    const auto count = u16_at(data_, at + 2);
    if (!count) return std::nullopt;

    Feature feature;
    feature.tag = features_[index].tag;
    feature.lookup_list_indices.reserve(*count);
    for (uint16_t i = 0; i < *count; ++i) {
        const auto lookup = u16_at(data_, at + 4 + size_t(i) * 2);
        if (!lookup) return std::nullopt;
        feature.lookup_list_indices.push_back(*lookup);
    }
    return feature;
}

} // namespace harfrust::ot

namespace harfrust::ot {

/// Port of `clear_substitution_flags`.
std::optional<bool> clear_substitution_flags(const ShapePlan& /*plan*/,
                                             const ShaperFont& /*font*/,
                                             harfrust::Buffer& buffer) {
    for (GlyphInfo& info : buffer.info_slice_mut()) info.clear_substituted();
    return false;
}

} // namespace harfrust::ot
