// Port of read-fonts-0.47.0/src/tables/feat.rs (+
// generated/generated_feat.rs).
//
// The Apple `feat` table names the font's feature types and their settings.
// `harfrust` reads it when building an AAT feature map; nothing in `usvg` does.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::feat {

/// Port of `FeatureName`.
struct FeatureName {
    uint16_t feature = 0;
    uint16_t n_settings = 0;
    uint32_t setting_table_offset = 0;
    uint16_t feature_flags = 0;
    uint16_t name_index = 0;

    /// Port of `FeatureName::is_exclusive`: bit 31 marks a mutually exclusive
    /// feature.
    [[nodiscard]] bool is_exclusive() const { return (feature_flags & 0x8000) != 0; }

    /// Port of `FeatureName::default_setting_index`: bit 30 puts the index in
    /// the low byte.
    [[nodiscard]] uint16_t default_setting_index() const {
        return (feature_flags & 0x4000) != 0 ? uint16_t(feature_flags & 0xFF) : 0;
    }
};

/// Port of `SettingName`.
struct SettingName {
    uint16_t setting = 0;
    uint16_t name_index = 0;
};

/// Port of `Feat`.
class Feat {
public:
    /// Port of `Feat::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("feat");
    /// Port of `Feat::MIN_SIZE`: version + count + two reserved fields.
    static constexpr size_t MIN_SIZE = 12;
    /// One `FeatureName` record.
    static constexpr size_t FEATURE_NAME_SIZE = 12;

    static std::optional<Feat> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Feat feat;
        feat.data_ = data;
        return feat;
    }

    uint16_t feature_name_count() const { return *data_.read_u16(4); }

    /// Port of `Feat::names`.
    std::vector<FeatureName> names() const {
        std::vector<FeatureName> out;
        const uint16_t count = feature_name_count();
        out.reserve(count);
        for (uint16_t i = 0; i < count; ++i) {
            const size_t base = MIN_SIZE + size_t(i) * FEATURE_NAME_SIZE;
            const auto feature = data_.read_u16(base);
            const auto n_settings = data_.read_u16(base + 2);
            const auto offset = data_.read_u32(base + 4);
            const auto flags = data_.read_u16(base + 8);
            const auto name = data_.read_u16(base + 10);
            if (!feature.has_value() || !n_settings.has_value() || !offset.has_value() ||
                !flags.has_value() || !name.has_value()) {
                break;
            }
            out.push_back(FeatureName{*feature, *n_settings, *offset, *flags, *name});
        }
        return out;
    }

    /// Port of `Feat::find`: the record for `feature`, by binary search (the
    /// table is sorted by feature code).
    std::optional<FeatureName> find(uint16_t feature) const {
        const auto all = names();
        size_t lo = 0;
        size_t hi = all.size();
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (all[mid].feature < feature) {
                lo = mid + 1;
            } else if (all[mid].feature > feature) {
                hi = mid;
            } else {
                return all[mid];
            }
        }
        return std::nullopt;
    }

    /// Port of `FeatureName::setting_table`.
    std::vector<SettingName> settings(const FeatureName& name) const {
        std::vector<SettingName> out;
        const size_t base = name.setting_table_offset;
        out.reserve(name.n_settings);
        for (uint16_t i = 0; i < name.n_settings; ++i) {
            const size_t entry = base + size_t(i) * 4;
            const auto setting = data_.read_u16(entry);
            const auto name_index = data_.read_u16(entry + 2);
            if (!setting.has_value() || !name_index.has_value()) break;
            out.push_back(SettingName{*setting, *name_index});
        }
        return out;
    }

private:
    FontData data_;
};

} // namespace read_fonts::tables::feat
