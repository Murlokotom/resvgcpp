// Port of read-fonts 0.47.0/src/tables/layout.rs + generated_layout.rs, and of
// harfrust's use of it in src/ot/map.rs.
//
// Only the parts `harfrust` reads are here: the GSUB/GPOS header, the
// ScriptList -> Script -> LangSys chain, the FeatureList and the LookupList.
// Every table is a borrowed view over sfnt bytes; nothing is copied until a
// shaper asks for the records.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "types.hpp"

namespace harfrust {
struct ShapePlan;
class ShaperFont;
class Buffer;
} // namespace harfrust

namespace harfrust::ot {

/// Port of `clear_substitution_flags`: drop `SUBSTITUTED` from every glyph, so a
/// later pass can tell what it substituted from what an earlier one did. USE
/// calls it before `rphf` and before `pref`.
[[nodiscard]] std::optional<bool> clear_substitution_flags(const ShapePlan& plan,
                                                           const ShaperFont& font,
                                                           harfrust::Buffer& buffer);

/// Port of `LookupFlag`.
struct LookupFlag {
    uint16_t bits = 0;

    static constexpr uint16_t RIGHT_TO_LEFT = 0x0001;
    static constexpr uint16_t IGNORE_BASE_GLYPHS = 0x0002;
    static constexpr uint16_t IGNORE_LIGATURES = 0x0004;
    static constexpr uint16_t IGNORE_MARKS = 0x0008;
    static constexpr uint16_t USE_MARK_FILTERING_SET = 0x0010;
    static constexpr uint16_t FLAG_MASK = 0x001F;
    static constexpr uint16_t VALID_BITS = uint16_t(~0x00E0);

    [[nodiscard]] constexpr bool contains(uint16_t other) const {
        return (bits & FLAG_MASK & other) != 0;
    }
    [[nodiscard]] constexpr bool operator==(const LookupFlag&) const = default;
};

/// Port of `layout::ScriptRecord`.
struct ScriptRecord {
    read_fonts::types::Tag tag;
    uint16_t offset = 0;
};

/// Port of `layout::LangSysRecord`.
struct LangSysRecord {
    read_fonts::types::Tag tag;
    uint16_t offset = 0;
};

/// Port of `layout::LangSys`.
struct LangSys {
    uint16_t required_feature_index = 0xFFFF;
    std::vector<uint16_t> feature_indices;
};

/// Port of read-fonts' `layout::Script`: a script's default LangSys and its
/// language systems.
///
/// C++ deviation: upstream this lives in the `read_fonts::tables::layout`
/// module, but the port keeps the layout types in `harfrust::ot` (they are the
/// only users). That puts it in the same scope as `harfrust::Script`, the ISO
/// 15924 tag, and one identifier cannot be both — so the table type takes a
/// `Table` suffix. Every use is local to the layout/map code.
struct ScriptTable {
    /// Offset to the default LangSys, 0 when absent.
    uint16_t default_lang_sys_offset = 0;
    std::vector<LangSysRecord> lang_sys_records;
};

/// Port of `layout::FeatureRecord`.
struct FeatureRecord {
    read_fonts::types::Tag tag;
    uint16_t offset = 0;
};

/// Port of `layout::Feature`.
struct Feature {
    read_fonts::types::Tag tag;
    std::vector<uint16_t> lookup_list_indices;
};

/// Port of `layout::Lookup`.
struct Lookup {
    uint16_t lookup_type = 0;
    LookupFlag flag;
    /// Offsets to the subtables, relative to the start of this Lookup.
    std::vector<uint16_t> subtable_offsets;
    /// Mark filtering set, present only with `USE_MARK_FILTERING_SET`.
    std::optional<uint16_t> mark_filtering_set;
    /// Where this Lookup starts in the table, so `offset + subtable_offsets[i]`
    /// is an absolute position.
    size_t offset = 0;
};

/// Port of `MAX_SYLLABLE_LOOKAHEAD`: how far past a match a syllable scanner
/// reads before it starts consulting the memo.
inline constexpr size_t MAX_SYLLABLE_LOOKAHEAD = 64;

/// Port of `SyllableLookaheadMemo`.
///
/// A syllable scanner reads a token, fails to match, rewinds and reads the
/// identical token again; on a run of joiners that is quadratic. The memo
/// records the `(state, token start)` pairs already scanned so a doomed revisit
/// can be cut short. Ordinary text never reads more than a few characters past
/// a match, so the vector stays empty.
class SyllableLookaheadMemo {
public:
    /// Port of `SyllableLookaheadMemo::new`.
    static SyllableLookaheadMemo new_() { return SyllableLookaheadMemo{}; }

    /// Port of `is_doomed_revisit`.
    [[nodiscard]] bool is_doomed_revisit(size_t p, size_t ts, uint32_t cs, size_t len) {
        if (seen_.empty()) seen_.assign(len, {UINT32_MAX, 0u});
        if (p >= seen_.size()) return false;
        auto& entry = seen_[p];
        const uint32_t state = cs;
        const uint32_t start = uint32_t(ts);
        if (entry.first == state && entry.second < start) return true;
        entry = {state, start};
        return false;
    }

private:
    std::vector<std::pair<uint32_t, uint32_t>> seen_;
};

/// The parsed GSUB or GPOS header, with every list it points at.
///
/// Port of the layout header (`gsub.rs`/`gpos.rs` share it) plus the accessors
/// harfrust calls: `script_list`, `feature_list`, `lookup_list`.
class LayoutTable {
public:
    LayoutTable() = default;

    /// Parses the table at `data` (the whole GSUB/GPOS table).
    static LayoutTable new_(std::span<const uint8_t> data);

    [[nodiscard]] bool is_valid() const { return valid_; }
    [[nodiscard]] uint16_t major() const { return major_; }
    [[nodiscard]] uint16_t minor() const { return minor_; }

    [[nodiscard]] const std::vector<ScriptRecord>& script_records() const { return scripts_; }
    [[nodiscard]] const std::vector<FeatureRecord>& feature_records() const { return features_; }
    [[nodiscard]] const std::vector<Lookup>& lookups() const { return lookups_; }

    /// Port of `ScriptList::find_script_index`: the record whose tag matches.
    [[nodiscard]] std::optional<size_t> find_script_index(read_fonts::types::Tag tag) const;

    /// Port of the `Script` read at `record`.
    [[nodiscard]] std::optional<ScriptTable> read_script(size_t index) const;

    /// Port of `Script::default_lang_sys` / `lang_sys_records` lookup.
    ///
    /// `tag` is a LangSysRecord tag; an all-zero tag selects the default
    /// LangSys, which is how Rust spells "no language".
    [[nodiscard]] std::optional<LangSys> read_lang_sys(size_t script_index,
                                                       read_fonts::types::Tag tag) const;

    /// Port of `FeatureList::get`: the feature at `index`.
    [[nodiscard]] std::optional<Feature> read_feature(size_t index) const;

    /// Port of `LookupList::get`: the lookup at `index`.
    [[nodiscard]] const Lookup* lookup(size_t index) const {
        return index < lookups_.size() ? &lookups_[index] : nullptr;
    }

    /// The whole GSUB/GPOS table bytes, which the lookup builders slice into
    /// subtables (offsets are relative to the table start).
    [[nodiscard]] std::span<const uint8_t> data() const { return data_; }

private:
    std::span<const uint8_t> data_{};
    bool valid_ = false;
    uint16_t major_ = 0;
    uint16_t minor_ = 0;

    std::vector<ScriptRecord> scripts_;
    std::vector<FeatureRecord> features_;
    std::vector<Lookup> lookups_;

    /// Offsets of the Script, Feature and Lookup lists within `data_`.
    size_t script_list_at_ = 0;
    size_t feature_list_at_ = 0;
    size_t lookup_list_at_ = 0;
};

} // namespace harfrust::ot
