// Port of harfrust-0.16.1/src/ot/shaper/arabic_fallback.rs
//
// Legacy Arabic fonts predate OpenType: they ship Arabic glyphs at fixed glyph
// IDs rather than under Unicode presentation forms, and have no GSUB joining
// features at all. HarfBuzz still shapes them, by *synthesising* the lookups the
// font lacks from a table of presentation forms, serialising them into a
// standalone GSUB lookup image, and running that image through the normal apply
// path. This module is that synthesis.
//
// Two recipes: `new_unicode` for fonts whose cmap maps the presentation forms,
// and `new_win1256` for the Windows-1256 legacy layout, recognised by a glyph
// signature. Both build byte-for-byte GSUB lookup tables (`serialize_*`), which
// the port then parses with the same `build_lookup` the font's own tables go
// through — that is what keeps the fallback honest: it cannot diverge from real
// lookups, because it *is* one.

#include "ot/shaper/arabic_fallback.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "buffer.hpp"
#include "budget.hpp"
#include "ot/apply.hpp"
#include "ot/layout.hpp"
#include "ot/lookup/lookup.hpp"
#include "ot/data.hpp"
#include "ot/passes.hpp"
#include "ot/shaper/arabic_table.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust::ot {

namespace {

/// Port of `FALLBACK_FEATURES`: the four joining features, then `rlig` three
/// times (for `LIGATURE_3_TABLE`, `LIGATURE_TABLE` and `LIGATURE_MARK_TABLE`).
constexpr std::array<const char*, 7> FALLBACK_FEATURES = {
    "init", "medi", "fina", "isol", "rlig", "rlig", "rlig",
};

/// Port of `WIN1256_SIGNATURE`: HarfBuzz identifies legacy Windows-1256 Arabic
/// fonts by these fixed glyph IDs.
constexpr std::array<std::pair<uint32_t, uint16_t>, 5> WIN1256_SIGNATURE = {{
    {0x0627, 199},  // ALEF
    {0x0644, 225},  // LAM
    {0x0649, 236},  // ALEF MAKSURA
    {0x064A, 237},  // YEH
    {0x0652, 250},  // SUKUN
}};

constexpr std::array<std::pair<uint16_t, uint16_t>, 24> WIN1256_INIT_MAPPINGS = {{
    {198, 162}, {200, 4},   {201, 5},   {202, 5},   {203, 6},   {204, 7},
    {205, 9},   {206, 11},  {211, 13},  {212, 14},  {213, 15},  {214, 26},
    {218, 27},  {219, 30},  {221, 128}, {222, 131}, {223, 140}, {225, 141},
    {227, 142}, {228, 143}, {229, 144}, {236, 154}, {237, 154},
}};

constexpr std::array<std::pair<uint16_t, uint16_t>, 27> WIN1256_MEDI_MAPPINGS = {{
    {165, 170}, {178, 179}, {180, 185}, {198, 162}, {200, 4},   {201, 5},
    {202, 5},   {203, 6},   {204, 7},   {205, 9},   {206, 11},  {211, 13},
    {212, 14},  {213, 15},  {214, 26},  {218, 28},  {219, 31},  {221, 129},
    {222, 138}, {223, 140}, {225, 141}, {227, 142}, {228, 143}, {229, 149},
    {236, 154}, {237, 154}, {252, 255},
}};

constexpr std::array<std::pair<uint16_t, uint16_t>, 18> WIN1256_FINA_MAPPINGS = {{
    {165, 170}, {178, 179}, {180, 185}, {194, 2},   {195, 1},   {197, 3},
    {198, 181}, {199, 0},   {201, 159}, {204, 8},   {205, 10},  {206, 12},
    {218, 29},  {219, 127}, {229, 152}, {236, 160}, {237, 156}, {252, 255},
}};

constexpr std::array<std::pair<std::array<uint16_t, 2>, uint16_t>, 4>
    WIN1256_LAM_ALEF_LIGATURES = {{
        {{225, 199}, 165},
        {{225, 195}, 178},
        {{225, 194}, 180},
        {{225, 197}, 252},
    }};

constexpr std::array<std::pair<std::array<uint16_t, 2>, uint16_t>, 3>
    WIN1256_SHADDA_LIGATURES = {{
        {{248, 243}, 172},
        {{248, 245}, 173},
        {{248, 246}, 175},
    }};

/// Port of `FallbackLookup`: a synthesised lookup image plus the mask it runs
/// under.
using FallbackLookup = FallbackPlan::Lookup;


// ---------------------------------------------------------------------------
// Lookup image serialisation (GSUB format, big-endian)
// ---------------------------------------------------------------------------

/// Port of `write_u16`.
void write_u16(std::vector<uint8_t>& data, uint16_t value) {
    data.push_back(uint8_t(value >> 8));
    data.push_back(uint8_t(value & 0xFF));
}

/// Port of `patch_u16`.
void patch_u16(std::vector<uint8_t>& data, size_t offset, uint16_t value) {
    data[offset] = uint8_t(value >> 8);
    data[offset + 1] = uint8_t(value & 0xFF);
}

/// Port of `serialize_single_lookup`: a LookupTable wrapping a
/// SingleSubstFormat2 and its CoverageFormat1.
std::optional<std::vector<uint8_t>> serialize_single_lookup(
    const std::vector<std::pair<uint16_t, uint16_t>>& mappings, uint16_t flags) {
    if (mappings.size() > 0xFFFF) return std::nullopt;
    const uint16_t count = uint16_t(mappings.size());
    if (mappings.size() * 2 + 6 > 0xFFFF) return std::nullopt;
    const uint16_t coverage_offset = uint16_t(6 + mappings.size() * 2);

    std::vector<uint8_t> data;
    data.reserve(12 + mappings.size() * 4);

    // Lookup table: type 1 (single substitution), one subtable at offset 8.
    write_u16(data, 1);
    write_u16(data, flags);
    write_u16(data, 1);
    write_u16(data, 8);

    // SingleSubstFormat2 and its coverage table.
    write_u16(data, 2);
    write_u16(data, coverage_offset);
    write_u16(data, count);
    for (const auto& [glyph, substitute] : mappings) {
        (void)glyph;
        write_u16(data, substitute);
    }
    write_u16(data, 1);
    write_u16(data, count);
    for (const auto& [glyph, substitute] : mappings) {
        (void)substitute;
        write_u16(data, glyph);
    }

    return data;
}

/// Port of `serialize_ligature_lookup`: a LookupTable wrapping a
/// LigatureSubstFormat1. `N` is the component count.
std::optional<std::vector<uint8_t>> serialize_ligature_lookup(
    const std::vector<std::pair<std::vector<uint16_t>, uint16_t>>& ligatures,
    size_t component_count, uint16_t flags) {
    constexpr size_t LOOKUP_SIZE = 8;

    std::vector<size_t> set_starts;
    for (size_t index = 0; index < ligatures.size(); ++index) {
        if (index == 0 || ligatures[index].first[0] != ligatures[index - 1].first[0]) {
            set_starts.push_back(index);
        }
    }
    if (set_starts.size() > 0xFFFF || component_count > 0xFFFF) return std::nullopt;
    const uint16_t set_count = uint16_t(set_starts.size());
    const uint16_t component_count_u16 = uint16_t(component_count);

    std::vector<uint8_t> data;

    // Lookup table: type 4 (ligature substitution), one subtable at offset 8.
    write_u16(data, 4);
    write_u16(data, flags);
    write_u16(data, 1);
    write_u16(data, uint16_t(LOOKUP_SIZE));

    // LigatureSubstFormat1 header. Fill offsets once their targets are written.
    write_u16(data, 1);
    const size_t coverage_offset_position = data.size();
    write_u16(data, 0);
    write_u16(data, set_count);
    const size_t set_offsets_position = data.size();
    for (size_t i = 0; i < set_starts.size(); ++i) write_u16(data, 0);

    if (data.size() - LOOKUP_SIZE > 0xFFFF) return std::nullopt;
    const uint16_t coverage_offset = uint16_t(data.size() - LOOKUP_SIZE);
    patch_u16(data, coverage_offset_position, coverage_offset);
    write_u16(data, 1);
    write_u16(data, set_count);
    for (size_t set_start : set_starts) write_u16(data, ligatures[set_start].first[0]);

    for (size_t set_index = 0; set_index < set_starts.size(); ++set_index) {
        const size_t set_start = set_starts[set_index];
        const size_t set_end = (set_index + 1 < set_starts.size()) ? set_starts[set_index + 1]
                                                                  : ligatures.size();
        const size_t set_start_in_data = data.size();
        if (set_start_in_data - LOOKUP_SIZE > 0xFFFF) return std::nullopt;
        const uint16_t set_offset = uint16_t(set_start_in_data - LOOKUP_SIZE);
        patch_u16(data, set_offsets_position + set_index * 2, set_offset);

        if (set_end - set_start > 0xFFFF) return std::nullopt;
        const uint16_t ligature_count = uint16_t(set_end - set_start);
        write_u16(data, ligature_count);
        const size_t ligature_offsets_position = data.size();
        for (size_t i = set_start; i < set_end; ++i) write_u16(data, 0);

        for (size_t ligature_index = 0; ligature_index < set_end - set_start; ++ligature_index) {
            const auto& [components, ligature] = ligatures[set_start + ligature_index];
            if (data.size() - set_start_in_data > 0xFFFF) return std::nullopt;
            const uint16_t ligature_offset = uint16_t(data.size() - set_start_in_data);
            patch_u16(data, ligature_offsets_position + ligature_index * 2, ligature_offset);
            write_u16(data, ligature);
            write_u16(data, component_count_u16);
            for (size_t k = 1; k < components.size(); ++k) write_u16(data, components[k]);
        }
    }

    return data;
}

/// Port of `cache_synthesized_subst`: parse a synthesised image with the same
/// `build_lookup_at` a real table goes through.
std::optional<CachedLookup> cache_synthesized_subst(const std::vector<uint8_t>& data) {
    // The image is one LookupTable beginning at offset 0. Upstream feeds that
    // straight to `build_lookup_at`; the port's `build_lookup` takes a table and
    // an index, so the image is wrapped in a synthetic GSUB header: version
    // 1.0, no scripts, no features, one lookup at offset 10 — then the parser
    // reads the real lookup out of it.
    std::vector<uint8_t> wrapper;
    wrapper.reserve(data.size() + 12);
    // GSUB header: major, minor, scriptList, featureList, lookupList.
    write_u16(wrapper, 1);
    write_u16(wrapper, 0);
    write_u16(wrapper, 0);   // ScriptList offset
    write_u16(wrapper, 0);   // FeatureList offset
    write_u16(wrapper, 10);  // LookupList offset
    // LookupList: one lookup, at offset 4 from the list.
    write_u16(wrapper, 1);
    write_u16(wrapper, 4);
    wrapper.insert(wrapper.end(), data.begin(), data.end());

    const LayoutTable table = LayoutTable::new_(std::span<const uint8_t>(wrapper));
    if (!table.is_valid()) return std::nullopt;
    Budget budget = Budget::for_table_bytes(wrapper.size());
    return build_lookup(table, 0, true, budget);
}

/// Port of `glyph_for_codepoint`.
std::optional<uint16_t> glyph_for_codepoint(const ShaperFont& font, uint16_t codepoint) {
    const auto glyph = font.nominal_glyph(codepoint);
    if (!glyph.has_value() || *glyph > 0xFFFF) return std::nullopt;
    return uint16_t(*glyph);
}

/// Port of `add_direct_single_lookup`.
void add_direct_single_lookup(std::vector<FallbackLookup>& lookups, Mask mask,
                              const std::vector<std::pair<uint16_t, uint16_t>>& mappings) {
    if (mask == 0) return;
    const auto data = serialize_single_lookup(mappings, lookup_flags::IGNORE_MARKS);
    if (!data.has_value()) return;
    const auto lookup = cache_synthesized_subst(*data);
    if (lookup.has_value()) lookups.push_back(FallbackLookup{mask, *lookup});
}

/// Port of `add_direct_ligature_lookup`.
void add_direct_ligature_lookup(
    std::vector<FallbackLookup>& lookups, Mask mask,
    const std::vector<std::pair<std::vector<uint16_t>, uint16_t>>& ligatures, uint16_t flags,
    size_t component_count) {
    if (mask == 0) return;
    const auto data = serialize_ligature_lookup(ligatures, component_count, flags);
    if (!data.has_value()) return;
    const auto lookup = cache_synthesized_subst(*data);
    if (lookup.has_value()) lookups.push_back(FallbackLookup{mask, *lookup});
}

/// Port of `synthesize_single_lookup`: map each presentation form through the
/// font's cmap, keeping only pairs the font actually distinguishes.
std::optional<FallbackLookup> synthesize_single_lookup(const ShaperFont& font,
                                                       size_t feature_index, Mask mask) {
    std::vector<std::pair<uint16_t, uint16_t>> mappings;
    mappings.reserve(arabic_table::SHAPING_TABLE.size());
    for (const auto& [codepoint, forms] : arabic_table::SHAPING_TABLE) {
        const uint16_t form = forms[feature_index];
        if (form == 0) continue;

        const auto glyph = glyph_for_codepoint(font, codepoint);
        if (!glyph.has_value()) continue;
        const auto substitute = glyph_for_codepoint(font, form);
        if (!substitute.has_value()) continue;
        if (*glyph != *substitute) mappings.push_back({*glyph, *substitute});
    }
    if (mappings.empty()) return std::nullopt;

    // `stable_sort_by(&mut mappings, |a, b| a.0.cmp(&b.0))`.
    std::stable_sort(mappings.begin(), mappings.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });

    const auto data = serialize_single_lookup(mappings, lookup_flags::IGNORE_MARKS);
    if (!data.has_value()) return std::nullopt;
    const auto lookup = cache_synthesized_subst(*data);
    if (!lookup.has_value()) return std::nullopt;
    return FallbackLookup{mask, *lookup};
}

/// Port of `synthesize_ligature_lookup`.
std::optional<FallbackLookup> synthesize_ligature_lookup(
    const ShaperFont& font, const std::vector<std::pair<std::vector<uint16_t>, uint16_t>>& rules,
    size_t component_count, uint16_t flags, Mask mask) {
    std::vector<std::pair<std::vector<uint16_t>, uint16_t>> ligatures;
    ligatures.reserve(rules.size());
    for (const auto& [codepoints, ligature_cp] : rules) {
        std::vector<uint16_t> component_glyphs;
        component_glyphs.reserve(codepoints.size());
        bool matched = true;
        for (uint16_t codepoint : codepoints) {
            const auto component = glyph_for_codepoint(font, codepoint);
            if (!component.has_value()) {
                matched = false;
                break;
            }
            component_glyphs.push_back(*component);
        }
        if (!matched) continue;

        const auto ligature = glyph_for_codepoint(font, ligature_cp);
        if (!ligature.has_value()) continue;
        ligatures.push_back({component_glyphs, *ligature});
    }
    if (ligatures.empty()) return std::nullopt;

    std::stable_sort(ligatures.begin(), ligatures.end(), [](const auto& a, const auto& b) {
        return a.first[0] < b.first[0];
    });

    const auto data = serialize_ligature_lookup(ligatures, component_count, flags);
    if (!data.has_value()) return std::nullopt;
    const auto lookup = cache_synthesized_subst(*data);
    if (!lookup.has_value()) return std::nullopt;
    return FallbackLookup{mask, *lookup};
}

/// Port of `is_win1256_font`.
bool is_win1256_font(const ShaperFont& font) {
    for (const auto& [codepoint, glyph] : WIN1256_SIGNATURE) {
        const auto actual = font.nominal_glyph(codepoint);
        if (!actual.has_value() || *actual != uint32_t(glyph)) return false;
    }
    return true;
}

/// Port of `new_unicode`.
std::optional<std::vector<FallbackLookup>> new_unicode(const ShapePlan& plan,
                                                      const ShaperFont& font) {
    std::vector<FallbackLookup> lookups;
    lookups.reserve(FALLBACK_FEATURES.size());

    for (size_t feature_index = 0; feature_index < FALLBACK_FEATURES.size(); ++feature_index) {
        const Tag feature = tag_from_bytes(
            FALLBACK_FEATURES[feature_index][0], FALLBACK_FEATURES[feature_index][1],
            FALLBACK_FEATURES[feature_index][2], FALLBACK_FEATURES[feature_index][3]);
        const Mask mask = plan.ot_map.get_1_mask(feature);
        if (mask == 0) continue;

        std::optional<FallbackLookup> lookup;
        switch (feature_index) {
            case 0:
            case 1:
            case 2:
            case 3:
                lookup = synthesize_single_lookup(font, feature_index, mask);
                break;
            case 4: {
                std::vector<std::pair<std::vector<uint16_t>, uint16_t>> rules;
                for (const auto& [cps, lig] : arabic_table::LIGATURE_3_TABLE) {
                    rules.push_back({{cps[0], cps[1], cps[2]}, lig});
                }
                lookup = synthesize_ligature_lookup(font, rules, 3, lookup_flags::IGNORE_MARKS,
                                                    mask);
                break;
            }
            case 5: {
                std::vector<std::pair<std::vector<uint16_t>, uint16_t>> rules;
                for (const auto& [cps, lig] : arabic_table::LIGATURE_TABLE) {
                    rules.push_back({{cps[0], cps[1]}, lig});
                }
                lookup = synthesize_ligature_lookup(font, rules, 2, lookup_flags::IGNORE_MARKS,
                                                    mask);
                break;
            }
            case 6: {
                std::vector<std::pair<std::vector<uint16_t>, uint16_t>> rules;
                for (const auto& [cps, lig] : arabic_table::LIGATURE_MARK_TABLE) {
                    rules.push_back({{cps[0], cps[1]}, lig});
                }
                lookup = synthesize_ligature_lookup(font, rules, 2, 0, mask);
                break;
            }
            default:
                break;
        }
        if (lookup.has_value()) lookups.push_back(*lookup);
    }

    if (lookups.empty()) return std::nullopt;
    return lookups;
}

/// Port of `new_win1256`.
std::optional<std::vector<FallbackLookup>> new_win1256(const ShapePlan& plan,
                                                      const ShaperFont& font) {
    if (!is_win1256_font(font)) return std::nullopt;

    std::vector<FallbackLookup> lookups;

    {
        std::vector<std::pair<std::vector<uint16_t>, uint16_t>> rules;
        for (const auto& [cps, lig] : WIN1256_LAM_ALEF_LIGATURES) {
            rules.push_back({{cps[0], cps[1]}, lig});
        }
        add_direct_ligature_lookup(lookups, plan.ot_map.get_1_mask(tag_from_bytes('r', 'l', 'i', 'g')),
                                   rules, lookup_flags::IGNORE_MARKS, 2);
    }
    add_direct_single_lookup(lookups, plan.ot_map.get_1_mask(tag_from_bytes('i', 'n', 'i', 't')),
                             std::vector<std::pair<uint16_t, uint16_t>>(WIN1256_INIT_MAPPINGS.begin(),
                                                                        WIN1256_INIT_MAPPINGS.end()));
    add_direct_single_lookup(lookups, plan.ot_map.get_1_mask(tag_from_bytes('m', 'e', 'd', 'i')),
                             std::vector<std::pair<uint16_t, uint16_t>>(WIN1256_MEDI_MAPPINGS.begin(),
                                                                        WIN1256_MEDI_MAPPINGS.end()));
    add_direct_single_lookup(lookups, plan.ot_map.get_1_mask(tag_from_bytes('f', 'i', 'n', 'a')),
                             std::vector<std::pair<uint16_t, uint16_t>>(WIN1256_FINA_MAPPINGS.begin(),
                                                                        WIN1256_FINA_MAPPINGS.end()));
    {
        std::vector<std::pair<std::vector<uint16_t>, uint16_t>> rules;
        for (const auto& [cps, lig] : WIN1256_SHADDA_LIGATURES) {
            rules.push_back({{cps[0], cps[1]}, lig});
        }
        add_direct_ligature_lookup(lookups, plan.ot_map.get_1_mask(tag_from_bytes('r', 'l', 'i', 'g')),
                                   rules, 0, 2);
    }

    if (lookups.empty()) return std::nullopt;
    return lookups;
}

} // namespace

/// Port of `FallbackPlan::new`: `new_unicode` first, then the Windows-1256
/// recipe.
std::optional<FallbackPlan> FallbackPlan::new_(const ShapePlan& plan, const ShaperFont& font) {
    if (auto unicode = new_unicode(plan, font); unicode.has_value()) {
        return FallbackPlan{std::move(*unicode)};
    }
    if (auto win1256 = new_win1256(plan, font); win1256.has_value()) {
        return FallbackPlan{std::move(*win1256)};
    }
    return std::nullopt;
}

/// Port of `apply`.
void FallbackPlan::apply(const ShaperFont& font, harfrust::Buffer& buffer) const {
    const harfrust::LayoutData font_layout = font.layout();
    const LayoutData apply_layout{font_layout.ot, font_layout.units_per_em};
    ApplyContext ctx(LayoutTableKind::Gsub, apply_layout, Scale::default_(), buffer);
    ctx.is_subst = true;

    for (const FallbackPlan::Lookup& entry : lookups) {
        ctx.set_lookup_mask(entry.mask);
        apply_synthesized_subst_lookup(ctx, entry.lookup);
    }
}

/// Port of the `apply_synthesized_subst_lookup` entry point: same loop as
/// `apply_string` for a forward, non-reversed substitution lookup, but without
/// the per-lookup stage bookkeeping.
void apply_synthesized_subst_lookup(ApplyContext& ctx, const CachedLookup& lookup) {
    if (ctx.buffer->is_empty() || ctx.lookup_mask() == 0) return;

    // Charged as in `apply_string`, which HarfBuzz uses for these too.
    if (!ctx.buffer->charge_ops(ctx.buffer->len() / 16)) return;

    ctx.lookup_props = lookup.props;
    ctx.update_matchers();
    ctx.buffer->clear_output();
    ctx.buffer->set_idx(0);
    apply_forward(ctx, lookup);
    ctx.buffer->sync();
}

} // namespace harfrust::ot
