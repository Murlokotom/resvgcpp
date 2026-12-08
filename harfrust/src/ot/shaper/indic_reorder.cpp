// Port of harfrust-0.16.1/src/ot/shaper/indic.rs, part 2: the two reordering
// passes.
//
// The initial pass, run between `locl`/`ccmp` and the basic features, finds the
// base consonant of each syllable, assigns every glyph its position class, then
// sorts the syllable by that class. The final pass, run after the basic
// features, moves pre-base matras and the reph to where the substitutions
// actually left room for them.
//
// The base search cannot be simplified: it wants the first consonant (reading
// backwards) that has no below-base or post-base form, with a leading Ra/Reph
// excluded when the syllable has more consonants. Upstream's step numbering is
// kept in the comments so the code can be checked against the spec in order.

#include "ot/shaper/indic.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>

#include "buffer.hpp"
#include "buffer_glyph.hpp"
#include "normalize.hpp"
#include "ot/data.hpp"
#include "ot/lookup/lookup.hpp"
#include "ot/lookup/would_apply.hpp"
#include "ot/shaper/indic_machine.hpp"
#include "ot/shaper/mod.hpp"
#include "ot/shaper/syllabic.hpp"
#include "plan.hpp"
#include "shaper_font.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

using indic_category::OT_CM;
using indic_category::OT_DOTTEDCIRCLE;
using indic_category::OT_H;
using indic_category::OT_M;
using indic_category::OT_MPst;
using indic_category::OT_N;
using indic_category::OT_Repha;
using indic_category::OT_RS;
using indic_category::OT_SM;
using indic_category::OT_ZWJ;
using indic_category::OT_ZWNJ;

using indic_position::POS_AFTER_MAIN;
using indic_position::POS_AFTER_POST;
using indic_position::POS_AFTER_SUB;
using indic_position::POS_BASE_C;
using indic_position::POS_BELOW_C;
using indic_position::POS_END;
using indic_position::POS_POST_C;
using indic_position::POS_PRE_C;
using indic_position::POS_PRE_M;
using indic_position::POS_RA_TO_BECOME_REPH;
using indic_position::POS_SMVD;
using indic_position::POS_START;

namespace {

/// Port of `check_max_ops`: fail the buffer once `would_substitute` calls have
/// spent the operation budget.
void check_max_ops(Buffer& buffer) {
    if (buffer.max_ops() < 0) buffer.set_successful(false);
}

/// Port of `consonant_position_from_ot`.
///
/// Old-spec fonts order the pair Consonant,Virama and new-spec ones
/// Virama,Consonant, but broken fonts copy lookups across the two, so both
/// orders are tried — Uniscribe accepts them. `vatu` is checked alongside
/// `blwf` for https://github.com/harfbuzz/harfbuzz/issues/1587.
uint8_t consonant_position_from_ot(const ShapePlan& plan, const IndicShapePlan& indic_plan,
                                   const OtData& ot, uint32_t consonant, uint32_t virama,
                                   int32_t* max_ops) {
    const uint32_t virama_consonant[2] = {virama, consonant};
    const uint32_t consonant_virama[2] = {consonant, virama};
    for (const std::span<const uint32_t> pair : {std::span<const uint32_t>(virama_consonant),
                                                 std::span<const uint32_t>(consonant_virama)}) {
        if (indic_plan.blwf.would_substitute(plan.ot_map, ot, pair, max_ops) ||
            indic_plan.vatu.would_substitute(plan.ot_map, ot, pair, max_ops)) {
            return POS_BELOW_C;
        }
    }
    for (const std::span<const uint32_t> pair : {std::span<const uint32_t>(virama_consonant),
                                                 std::span<const uint32_t>(consonant_virama)}) {
        if (indic_plan.pstf.would_substitute(plan.ot_map, ot, pair, max_ops)) return POS_POST_C;
    }
    for (const std::span<const uint32_t> pair : {std::span<const uint32_t>(virama_consonant),
                                                 std::span<const uint32_t>(consonant_virama)}) {
        if (indic_plan.pref.would_substitute(plan.ot_map, ot, pair, max_ops)) return POS_POST_C;
    }
    return POS_BASE_C;
}

/// Port of `update_consonant_positions`.
void update_consonant_positions(const ShapePlan& plan, const IndicShapePlan& indic_plan,
                                const ShaperFont& font, Buffer& buffer) {
    std::optional<uint32_t> virama_glyph;
    if (indic_plan.config.virama != 0) virama_glyph = font.nominal_glyph(indic_plan.config.virama);

    if (!virama_glyph.has_value()) return;

    const harfrust::LayoutData font_layout = font.layout();
    if (font_layout.ot == nullptr) return;
    const size_t len = std::min(buffer.len(), buffer.glyph_infos().size());
    for (size_t i = 0; i < len; ++i) {
        GlyphInfo& info = buffer.glyph_infos_mut()[i];
        if (info.get_indic_position() != POS_BASE_C) continue;
        const uint32_t consonant = info.glyph_id;
        int32_t max_ops = buffer.max_ops();
        info.set_indic_position(consonant_position_from_ot(plan, indic_plan, *font_layout.ot,
                                                          consonant, *virama_glyph, &max_ops));
        buffer.set_max_ops(max_ops);
    }
    check_max_ops(buffer);
}

/// Port of `initial_reordering_consonant_syllable`.
bool initial_reordering_consonant_syllable(const ShapePlan& plan, const IndicShapePlan& indic_plan,
                                           const ShaperFont& font, size_t start, size_t end,
                                           Buffer& buffer);

/// Port of `initial_reordering_syllable`.
bool initial_reordering_syllable(const ShapePlan& plan, const IndicShapePlan& indic_plan,
                                 const ShaperFont& font, size_t start, size_t end,
                                 Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    if (start >= infos.size()) return false;

    const uint8_t syllable_type = uint8_t(infos[start].get_syllable() & 0x0F);
    switch (syllable_type) {
        // Vowels were given consonant-like categories, so let the consonant
        // logic run: "we made the vowels look like consonants".
        case uint8_t(SyllableType::VowelSyllable):
        case uint8_t(SyllableType::ConsonantSyllable):
            return initial_reordering_consonant_syllable(plan, indic_plan, font, start, end,
                                                         buffer);
        // Debated, but the branch is the same upstream.
        case uint8_t(SyllableType::StandaloneCluster):
            return initial_reordering_consonant_syllable(plan, indic_plan, font, start, end,
                                                         buffer);
        // Dotted circles were already inserted.
        case uint8_t(SyllableType::BrokenCluster):
            return initial_reordering_consonant_syllable(plan, indic_plan, font, start, end,
                                                         buffer);
        default:
            return true;
    }
}

} // namespace

/// Port of `initial_reordering`: the pause that runs before any basic feature.
std::optional<bool> initial_reordering_indic(const ShapePlan& plan, const ShaperFont& font,
                                             Buffer& buffer) {
    bool ret = false;

    const IndicShapePlan& indic_plan = plan.data_as<IndicShapePlan>();

    update_consonant_positions(plan, indic_plan, font, buffer);
    if (insert_dotted_circles(font, buffer, uint8_t(SyllableType::BrokenCluster), OT_DOTTEDCIRCLE,
                              std::optional<uint8_t>(OT_Repha), std::optional<uint8_t>(POS_END))
            .value_or(false)) {
        ret = true;
    }

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        // locl, ccmp, or inserted dotted-circles may have pushed a piece over
        // the limit again; final reordering needs to see the same pieces.
        record_syllable_cut(buffer, start, end);
        if (!initial_reordering_syllable(plan, indic_plan, font, start, end, buffer)) {
            buffer.index_failed();
        }
        start = end;
        end = buffer.next_syllable(start);
    }

    return ret;
}

namespace {

/// Port of `initial_reordering_consonant_syllable`. 560 lines upstream, and
/// every step is ordered by the spec, so the port keeps the numbering.
bool initial_reordering_consonant_syllable(const ShapePlan& plan, const IndicShapePlan& indic_plan,
                                           const ShaperFont& font, size_t start, size_t end,
                                           Buffer& buffer) {
    const harfrust::LayoutData font_layout = font.layout();
    if (font_layout.ot == nullptr) return false;
    const OtData& ot = *font_layout.ot;

    {
        auto& infos = buffer.glyph_infos_mut();
        const size_t live = std::min({end, infos.size(), buffer.len()});
        if (start + 3 <= live) {
            // https://github.com/harfbuzz/harfbuzz/issues/435#issuecomment-335560167
            // For compatibility with legacy usage in Kannada, Ra+h+ZWJ must
            // behave like Ra+ZWJ+h.
            if (buffer.script().has_value() && *buffer.script() == Script::KANNADA &&
                indic_is_one_of(infos[start], category_flag(indic_category::OT_Ra)) &&
                indic_is_one_of(infos[start + 1], category_flag(OT_H)) &&
                indic_is_one_of(infos[start + 2], category_flag(OT_ZWJ))) {
                buffer.merge_clusters(start + 1, start + 3);
                std::swap(buffer.glyph_infos_mut()[start + 1],
                          buffer.glyph_infos_mut()[start + 2]);
            }
        }
    }

    auto& infos = buffer.glyph_infos_mut();
    const size_t live = std::min({end, infos.size(), buffer.len()});

    // 1. Find the base consonant.
    //
    // Starting from the end of the syllable, move backwards until a consonant is
    // found that does not have a below-base or post-base form (post-base forms
    // have to follow below-base forms), or that is not a pre-base-reordering Ra,
    // or arrive at the first consonant. The consonant stopped at is the base.
    size_t base = end;
    bool has_reph = false;

    {
        size_t limit = start;
        uint32_t max_ops = uint32_t(buffer.max_ops());

        const bool rphf_at_start =
            indic_plan.mask_array[indic_feature::RPHF] != 0 && start + 3 <= end &&
            ((indic_plan.config.reph_mode == RephMode::Implicit &&
              !indic_is_joiner(infos[start + 2])) ||
             (indic_plan.config.reph_mode == RephMode::Explicit &&
              infos[start + 2].get_indic_category() == OT_ZWJ));

        if (rphf_at_start) {
            const uint32_t glyphs[3] = {
                infos[start].glyph_id,
                infos[start + 1].glyph_id,
                indic_plan.config.reph_mode == RephMode::Explicit ? infos[start + 2].glyph_id : 0,
            };
            int32_t max = static_cast<int32_t>(max_ops);
            const bool forms_reph =
                indic_plan.rphf.would_substitute(plan.ot_map, ot,
                                                 std::span<const uint32_t>(glyphs, 2), &max) ||
                (indic_plan.config.reph_mode == RephMode::Explicit &&
                 indic_plan.rphf.would_substitute(plan.ot_map, ot,
                                                  std::span<const uint32_t>(glyphs, 3), &max));
            buffer.set_max_ops(max);
            check_max_ops(buffer);
            if (forms_reph) {
                limit += 2;
                while (limit < end && indic_is_joiner(infos[limit])) limit += 1;
                base = start;
                has_reph = true;
            }
        } else if (indic_plan.config.reph_mode == RephMode::LogRepha &&
                   infos[start].get_indic_category() == OT_Repha) {
            limit += 1;
            while (limit < end && indic_is_joiner(infos[limit])) limit += 1;
            base = start;
            has_reph = true;
        }

        {
            size_t i = end;
            bool seen_below = false;
            while (true) {
                i -= 1;
                const GlyphInfo& info = infos[i];
                if (indic_is_consonant(info)) {
                    if (info.get_indic_position() != POS_BELOW_C &&
                        (info.get_indic_position() != POS_POST_C || seen_below)) {
                        base = i;
                        break;
                    }
                    if (info.get_indic_position() == POS_BELOW_C) seen_below = true;

                    // Pre-base-reordering Ra's are marked POS_POST_C, so they
                    // are skipped by the test above already.
                    base = i;
                } else {
                    // A ZWJ after a Halant stops the base search and requests an
                    // explicit half form. A ZWJ before a Halant requests a
                    // subjoined form instead, so the search continues — which is
                    // what makes Bengali Ra,H,Ya subjoin Ya.
                    if (start < i && info.get_indic_category() == OT_ZWJ &&
                        infos[i - 1].get_indic_category() == OT_H) {
                        break;
                    }
                }

                if (i <= limit) break;
            }
        }

        // Only for unforced Reph (not Ra,H,ZWJ): with no other consonant, no
        // Reph forms and Ra becomes the base.
        if (has_reph && base == start && limit - base <= 2) has_reph = false;
    }

    // 2. Matra decomposition and 3. mark canonical order are both done by
    // `normalize()`.

    // Reorder characters: everything before the base is at most pre-base.
    for (size_t i = start; i < base && i < live; ++i) {
        infos[i].set_indic_position(
            std::min(POS_PRE_C, infos[i].get_indic_position()));
    }
    if (base < end && base < live) infos[base].set_indic_position(POS_BASE_C);
    if (has_reph && start < live) infos[start].set_indic_position(POS_RA_TO_BECOME_REPH);

    // For old-style Indic script tags, move the first post-base Halant after the
    // last consonant. Uniscribe does this only when no Halant already follows
    // the last consonant; the tests upstream lists show that holds for Kannada,
    // so Kannada is excluded. Keep the exclusion.
    if (indic_plan.is_old_spec) {
        const bool disallow_double_halants =
            buffer.script().has_value() && *buffer.script() == Script::KANNADA;
        for (size_t i = base + 1; i < end && i < live; ++i) {
            if (infos[i].get_indic_category() != OT_H) continue;
            size_t j = end - 1;
            while (j > i) {
                const GlyphInfo& info = infos[j];
                if (indic_is_consonant(info) ||
                    (disallow_double_halants && info.get_indic_category() == OT_H)) {
                    break;
                }
                j -= 1;
            }
            if (infos[j].get_indic_category() != OT_H && j > i) {
                // `rotate_left(1)` over `i..=j`.
                const GlyphInfo first = infos[i];
                for (size_t k = i; k < j; ++k) infos[k] = infos[k + 1];
                infos[j] = first;
            }
            break;
        }
    }

    // Attach misc marks to the previous character so they move with it.
    {
        uint8_t last_pos = POS_START;
        for (size_t i = start; i < end && i < live; ++i) {
            const GlyphInfo info = infos[i];
            const bool ok =
                (rb_flag_unsafe(info.get_indic_category()) &
                 (category_flag(OT_ZWJ) | category_flag(OT_ZWNJ) | category_flag(OT_N) |
                  category_flag(OT_RS) | category_flag(OT_CM) | category_flag(OT_H))) != 0;
            if (ok) {
                uint8_t pos = last_pos;
                if (info.get_indic_category() == OT_H && pos == POS_PRE_M) {
                    // Uniscribe doesn't move the Halant with a left matra.
                    // TEST: U+092B,U+093F,U+094DE
                    for (size_t j = i + 1; j > start; j -= 1) {
                        const uint8_t prev_pos = infos[j - 1].get_indic_position();
                        if (prev_pos != POS_PRE_M) {
                            pos = prev_pos;
                            break;
                        }
                    }
                }
                infos[i].set_indic_position(pos);
            } else if (info.get_indic_position() != POS_SMVD) {
                if (info.get_indic_category() == OT_MPst && i > start &&
                    infos[i - 1].get_indic_category() == OT_SM) {
                    infos[i - 1].set_indic_position(info.get_indic_position());
                }
                last_pos = info.get_indic_position();
            }
        }
    }

    // For post-base consonants let them own anything before them, since the last
    // consonant or matra.
    {
        size_t last = base;
        for (size_t i = base + 1; i < end && i < live; ++i) {
            const GlyphInfo info = infos[i];
            if (indic_is_consonant(info)) {
                for (size_t k = last + 1; k < i && k < live; ++k) {
                    if (infos[k].get_indic_position() < POS_SMVD) {
                        infos[k].set_indic_position(info.get_indic_position());
                    }
                }
                last = i;
            } else if ((rb_flag_unsafe(info.get_indic_category()) &
                        (category_flag(OT_M) | category_flag(OT_MPst))) != 0) {
                last = i;
            }
        }
    }

    // Sort by position, borrowing `syllable()` to remember the original order —
    // except for old-spec and over-long syllables, which merge all clusters
    // after the base instead.
    {
        const uint8_t syllable = infos[start].get_syllable();
        for (size_t i = start; i < end && i < live; ++i) {
            // We don't care about overflow: the value is unused when
            // `end - start > 127`.
            infos[i].set_syllable(uint8_t(i - start));
        }

        std::stable_sort(
            infos.begin() + static_cast<ptrdiff_t>(start),
            infos.begin() + static_cast<ptrdiff_t>(std::max(live, start)),
            [](const GlyphInfo& a, const GlyphInfo& b) {
                return a.get_indic_position() < b.get_indic_position();
            });

        // Find the base again; also note the left-matra extent.
        size_t first_left_mantra = end;
        size_t last_left_mantra = end;
        base = end;

        for (size_t i = start; i < live; ++i) {
            if (infos[i].get_indic_position() == POS_BASE_C) {
                base = i;
                break;
            } else if (infos[i].get_indic_position() == POS_PRE_M) {
                if (first_left_mantra == end) first_left_mantra = i;
                last_left_mantra = i;
            }
        }

        // The syllable range is in bounds from here on, so no lookup below can
        // return early and leave the syllables unrestored.

        // https://github.com/harfbuzz/harfbuzz/issues/3863
        if (first_left_mantra < last_left_mantra) {
            // No need to merge clusters, handled later.
            buffer.reverse_range(first_left_mantra, last_left_mantra + 1);
            // Reverse back nuktas, etc.
            size_t i = first_left_mantra;
            for (size_t j = i; j <= last_left_mantra && j < live; ++j) {
                if ((rb_flag_unsafe(infos[j].get_indic_category()) &
                     (category_flag(OT_M) | category_flag(OT_MPst))) != 0) {
                    buffer.reverse_range(i, j + 1);
                    i = j + 1;
                }
            }
        }

        // Things are out of control for post-base positions, so in old-spec
        // mode (where halants move) merge every cluster after the base;
        // otherwise follow the sort order and merge only what moved. Pre-base
        // merges are left to final reordering, which is why this cannot simply
        // be `buffer.sort()`.
        if (indic_plan.is_old_spec || end - start > 127) {
            buffer.merge_clusters(base, end);
        } else {
            // Note! `syllable()` is a one-byte field.
            for (size_t i = base; i < live; ++i) {
                const uint8_t order = infos[i].get_syllable();
                if (order == 255) continue;
                size_t mn = i;
                size_t mx = i;
                size_t j = start + order;
                while (j != i) {
                    mn = std::min(mn, j);
                    mx = std::max(mx, j);
                    const GlyphInfo& info = infos[j];
                    const size_t next = start + info.get_syllable();
                    infos[j].set_syllable(255);  // Don't process j again.
                    j = next;
                }
                buffer.merge_clusters(std::max(base, mn), mx + 1);
            }
        }

        // Put the syllable back.
        for (size_t i = start; i < end && i < live; ++i) infos[i].set_syllable(syllable);
    }

    // Set up the feature masks by position.
    {
        // Reph.
        for (size_t i = start; i < end && i < live; ++i) {
            if (infos[i].get_indic_position() != POS_RA_TO_BECOME_REPH) break;
            infos[i].mask |= indic_plan.mask_array[indic_feature::RPHF];
        }

        // Pre-base.
        Mask mask = indic_plan.mask_array[indic_feature::HALF];
        if (!indic_plan.is_old_spec && indic_plan.config.blwf_mode == BlwfMode::PreAndPost) {
            mask |= indic_plan.mask_array[indic_feature::BLWF];
        }
        for (size_t i = start; i < base && i < live; ++i) infos[i].mask |= mask;

        // Base (the mask is empty; upstream writes the OR to show the step).
        if (base < end && base < live) infos[base].mask |= 0;

        // Post-base.
        mask = indic_plan.mask_array[indic_feature::BLWF] |
               indic_plan.mask_array[indic_feature::ABVF] |
               indic_plan.mask_array[indic_feature::PSTF];
        for (size_t i = base + 1; i < end && i < live; ++i) infos[i].mask |= mask;
    }

    // Old-spec eye-lash Ra needs the BLWF mask on Ra and its halant: the feature
    // applies to Ra after the base, except when Ra,H,ZWJ asks for the eyelash
    // form explicitly.
    if (indic_plan.is_old_spec && buffer.script().has_value() &&
        *buffer.script() == Script::DEVANAGARI) {
        const size_t stop = base > 0 ? base - 1 : 0;
        for (size_t i = start; i < stop && i < live; ++i) {
            if (infos[i].get_indic_category() == indic_category::OT_Ra &&
                i + 1 < live && infos[i + 1].get_indic_category() == OT_H &&
                (i + 2 == base ||
                 (i + 2 < live && infos[i + 2].get_indic_category() != OT_ZWJ))) {
                infos[i].mask |= indic_plan.mask_array[indic_feature::BLWF];
                infos[i + 1].mask |= indic_plan.mask_array[indic_feature::BLWF];
            }
        }
    }

    // Find a Halant,Ra sequence and mark it for pre-base-reordering.
    constexpr size_t pref_len = 2;
    if (indic_plan.mask_array[indic_feature::PREF] != 0 && base + pref_len < end) {
        int32_t max = buffer.max_ops();
        for (size_t i = base + 1; i + pref_len <= end && i + 1 < live; ++i) {
            const uint32_t glyphs[2] = {infos[i].glyph_id, infos[i + 1].glyph_id};
            if (indic_plan.pref.would_substitute(plan.ot_map, ot, glyphs, &max)) {
                for (size_t k = i; k < i + pref_len && k < live; ++k) {
                    infos[k].mask |= indic_plan.mask_array[indic_feature::PREF];
                }
                break;
            }
        }
        buffer.set_max_ops(max);
        check_max_ops(buffer);
    }

    // Apply ZWJ/ZWNJ effects: the joiners disable CJCT simply by being there,
    // because CJCT does not skip them; a ZWNJ also disables HALF on the run it
    // interrupts.
    for (size_t i = start + 1; i < end && i < live; ++i) {
        const GlyphInfo info = infos[i];
        if (!indic_is_joiner(info)) continue;
        const bool non_joiner = info.get_indic_category() == OT_ZWNJ;
        size_t j = i;
        while (true) {
            j -= 1;
            if (non_joiner) infos[j].mask &= ~indic_plan.mask_array[indic_feature::HALF];
            if (j <= start || indic_is_consonant(infos[j])) break;
        }
    }

    return true;
}

} // namespace

namespace {

/// Port of `final_reordering_impl`.
bool final_reordering_impl(const ShapePlan& plan, const ShaperFont& font, size_t start, size_t end,
                           Buffer& buffer) {
    const IndicShapePlan& indic_plan = plan.data_as<IndicShapePlan>();

    // Ligation and multiple substitution may have eaten a halant. Recover the
    // case where we are sure a class of OT_H is wanted but has been lost.
    std::optional<uint32_t> virama_glyph;
    if (indic_plan.config.virama != 0) virama_glyph = font.nominal_glyph(indic_plan.config.virama);

    auto& infos = buffer.glyph_infos_mut();
    const size_t live = std::min({end, infos.size(), buffer.len()});

    if (virama_glyph.has_value()) {
        for (size_t i = start; i < live; ++i) {
            if (infos[i].glyph_id == *virama_glyph && infos[i].ligated() &&
                infos[i].multiplied()) {
                // This makes sure the glyph passes is_halant().
                infos[i].set_indic_category(OT_H);
                infos[i].clear_ligated_and_multiplied();
            }
        }
    }

    // 4. Final reordering: after the localized forms and basic shaping forms
    // have been applied, reorder before the remaining features run.

    bool try_pref = indic_plan.mask_array[indic_feature::PREF] != 0;

    size_t base = start;
    while (base < end && base < live) {
        if (infos[base].get_indic_position() >= POS_BASE_C) {
            if (try_pref && base + 1 < end) {
                for (size_t i = base + 1; i < live; ++i) {
                    const GlyphInfo info = infos[i];
                    if ((info.mask & indic_plan.mask_array[indic_feature::PREF]) != 0) {
                        if (!(info.substituted() && info.ligated_and_didnt_multiply())) {
                            // The pref candidate did not form; base is around
                            // here.
                            base = i;
                            while (base < end && base < live && indic_is_halant(infos[base])) {
                                base += 1;
                            }
                            if (base < end && base < live) {
                                infos[base].set_indic_position(POS_BASE_C);
                            }
                            try_pref = false;
                        }
                        break;
                    }
                }

                // The base was lost to trailing halants; there is nothing after
                // it to look at.
                if (base == end) break;
            }

            // For Malayalam, skip over unformed below- (but NOT post-) forms.
            if (buffer.script().has_value() && *buffer.script() == Script::MALAYALAM) {
                size_t i = base + 1;
                while (i < end && i < live) {
                    while (i < end && i < live && indic_is_joiner(infos[i])) i += 1;
                    if (i == end || i >= live || !indic_is_halant(infos[i])) break;

                    i += 1;  // Skip halant.

                    while (i < end && i < live && indic_is_joiner(infos[i])) i += 1;

                    if (i < end && i < live) {
                        GlyphInfo& info = infos[i];
                        if (indic_is_consonant(info) && info.get_indic_position() == POS_BELOW_C) {
                            base = i;
                            info.set_indic_position(POS_BASE_C);
                        }
                    }

                    i += 1;
                }
            }

            if (start < base && base < live &&
                infos[base].get_indic_position() > POS_BASE_C) {
                base -= 1;
            }

            break;
        }

        base += 1;
    }

    if (base == end && start < base && base > 0 && base - 1 < live &&
        indic_is_one_of(infos[base - 1], category_flag(OT_ZWJ))) {
        base -= 1;
    }

    if (base < end && base < live) {
        while (start < base &&
               indic_is_one_of(infos[base],
                               category_flag(OT_N) | category_flag(OT_H))) {
            base -= 1;
        }
    }

    // Reorder matras: a pre-base matra can move closer to the main consonant
    // depending on whether half forms formed. Actually the position is "after
    // the last standalone halant, after the initial matra position, and before
    // the main consonant". If ZWJ follows that halant the matra is NOT moved
    // after it; if ZWNJ follows, it is.
    if (start + 1 < end && start < base) {
        // If we lost track of base, position before the last thingy.
        size_t new_pos = base == end ? base - 2 : base - 1;

        // Malayalam / Tamil do not have "half" forms or explicit virama forms:
        // the glyphs `half` forms are chillus or ligated explicit viramas, and
        // the matra goes after them.
        if (!(buffer.script().has_value() &&
              (*buffer.script() == Script::MALAYALAM || *buffer.script() == Script::TAMIL))) {
            while (true) {
                while (new_pos > start &&
                       (rb_flag_unsafe(infos[new_pos].get_indic_category()) &
                        (category_flag(OT_M) | category_flag(OT_MPst) | category_flag(OT_H))) ==
                           0) {
                    new_pos -= 1;
                }

                // If we found no Halant we are done. Otherwise only proceed if
                // the Halant does not belong to the Matra itself.
                const GlyphInfo& info = infos[new_pos];
                if (indic_is_halant(info) && info.get_indic_position() != POS_PRE_M) {
                    if (new_pos + 1 < end && new_pos + 1 < live &&
                        infos[new_pos + 1].get_indic_category() == OT_ZWJ) {
                        // If ZWJ follows this halant, keep searching.
                        if (new_pos > start) {
                            new_pos -= 1;
                            continue;
                        }
                    }
                } else {
                    new_pos = start;  // No move.
                }

                break;
            }
        }

        if (start < new_pos && new_pos < live && infos[new_pos].get_indic_position() != POS_PRE_M) {
            // Now go see if there's actually any matras. Upstream iterates
            // `(start + 1..=new_pos).rev()`, so `i` runs from `new_pos` down to
            // `start + 1` and each step reads `i - 1`: the first step looks at
            // `new_pos - 1` and the last at `start`.
            {
                size_t i = new_pos;
                while (true) {
                    if (i - 1 < live && infos[i - 1].get_indic_position() == POS_PRE_M) {
                        const size_t old_pos = i - 1;
                        // Shouldn't actually happen.
                        if (old_pos < base && base <= new_pos && base > 0) base -= 1;

                        // `rotate_left(1)` over `old_pos..=new_pos`.
                        const GlyphInfo first = infos[old_pos];
                        for (size_t k = old_pos; k < new_pos; ++k) infos[k] = infos[k + 1];
                        infos[new_pos] = first;

                        // Note: this merge_clusters() is intentionally *after*
                        // the reordering. Indic matra reordering is special and
                        // tricky.
                        buffer.merge_clusters(new_pos, std::min(end, base + 1));

                        new_pos -= 1;
                    }
                    if (i == start + 1) break;
                    i -= 1;
                }
            }
        } else {
            for (size_t i = start; i < base && i < live; ++i) {
                if (infos[i].get_indic_position() == POS_PRE_M) {
                    buffer.merge_clusters(i, std::min(end, base + 1));
                    break;
                }
            }
        }
    }

    // Reorder reph: its original position is always the start of the syllable,
    // and it is reordered by what the basic forms produced.
    //
    // Two cases: a repha encoded as Ra,H (or Ra,H,ZWJ) moves only if it ligated;
    // a repha encoded separately moves only if it did NOT ligate (if it did, the
    // font is probably trying to make it work without the reordering).
    if (start + 1 < end && start < live &&
        infos[start].get_indic_position() == POS_RA_TO_BECOME_REPH &&
        ((infos[start].get_indic_category() == OT_Repha) ^
         infos[start].ligated_and_didnt_multiply())) {
        size_t new_reph_pos = start + 1;

        // A labelled block upstream (`'reph:`); written as a lambda so every
        // `break 'reph` below becomes a `return`.
        const auto find_new_reph_pos = [&]() -> size_t {
            size_t pos = start + 1;
            const RephPosition reph_pos = indic_plan.config.reph_pos;

            // 1. After post-base consonant forms: proceed to step 5.
            if (reph_pos != RephPosition::AfterPost) {
                // 2. After the first explicit halant between the first
                // post-reph consonant and the last main consonant; a following
                // ZWJ/ZWNJ moves it after that.
                pos = start + 1;
                while (pos < base && pos < live && !indic_is_halant(infos[pos])) pos += 1;

                if (pos < base && pos < live && indic_is_halant(infos[pos])) {
                    if (pos + 1 < base && pos + 1 < live && indic_is_joiner(infos[pos + 1])) {
                        pos += 1;
                    }
                    return pos;
                }

                // 3. After the main consonant: the first consonant past it that
                // is not ligated with the main one.
                if (reph_pos == RephPosition::AfterMain) {
                    pos = base;
                    while (pos + 1 < end && pos + 1 < live &&
                           infos[pos + 1].get_indic_position() <= POS_AFTER_MAIN) {
                        pos += 1;
                    }
                    if (pos < end) return pos;
                }

                // 4. Before the first post-base classified consonant.
                if (reph_pos == RephPosition::AfterSub) {
                    pos = base;
                    while (pos + 1 < end && pos + 1 < live &&
                           (rb_flag_unsafe(infos[pos + 1].get_indic_position()) &
                            (category_flag(POS_POST_C) | category_flag(POS_AFTER_POST) |
                             category_flag(POS_SMVD))) == 0) {
                        pos += 1;
                    }
                    if (pos < end) return pos;
                }
            }

            // 5. Copied from step 2: after the first explicit halant.
            pos = start + 1;
            while (pos < base && pos < live && !indic_is_halant(infos[pos])) pos += 1;

            if (pos < base && pos < live && indic_is_halant(infos[pos])) {
                if (pos + 1 < base && pos + 1 < live && indic_is_joiner(infos[pos + 1])) pos += 1;
                return pos;
            }
            // See https://github.com/harfbuzz/harfbuzz/issues/2298#issuecomment-615318654

            // 6. Otherwise the end of the syllable.
            pos = end - 1;
            while (pos > start && pos < live && infos[pos].get_indic_position() == POS_SMVD) {
                pos -= 1;
            }

            // If the Reph would end after a Matra,Halant sequence, put it before
            // that Halant so it can interact with the Matra; a plain
            // Consonant,Halant is left alone (Uniscribe does not do this).
            // TEST: U+0930,U+094D,U+0915,U+094B,U+094D
            if (pos < live && indic_is_halant(infos[pos])) {
                // An empty or inverted range means there are no matras to skip.
                for (size_t k = base + 1; k < pos && k < live; ++k) {
                    if ((rb_flag_unsafe(infos[k].get_indic_category()) &
                         (category_flag(OT_M) | category_flag(OT_MPst))) != 0) {
                        // Ok, got it.
                        pos -= 1;
                    }
                }
            }

            return pos;
        };

        new_reph_pos = find_new_reph_pos();

        // Move: `rotate_left(1)` over `start..=new_reph_pos`.
        buffer.merge_clusters(start, new_reph_pos + 1);
        if (new_reph_pos < live) {
            const GlyphInfo first = infos[start];
            for (size_t k = start; k < new_reph_pos; ++k) infos[k] = infos[k + 1];
            infos[new_reph_pos] = first;
            if (start < base && base <= new_reph_pos && base > 0) base -= 1;
        }
    }

    // Reorder pre-base-reordering consonants: only a glyph produced by
    // substitution during `pref` and only if it ligated.
    if (try_pref && base + 1 < end) {
        for (size_t i = base + 1; i < live; ++i) {
            const GlyphInfo info = infos[i];
            if ((info.mask & indic_plan.mask_array[indic_feature::PREF]) == 0) continue;
            if (info.ligated_and_didnt_multiply()) {
                // 2. The same target search as for a pre-base matra; 3. if not
                // found, immediately before the main consonant.
                size_t new_pos = base;
                if (!(buffer.script().has_value() &&
                      (*buffer.script() == Script::MALAYALAM ||
                       *buffer.script() == Script::TAMIL))) {
                    while (new_pos > start && new_pos - 1 < live &&
                           (rb_flag_unsafe(infos[new_pos - 1].get_indic_category()) &
                            (category_flag(OT_M) | category_flag(OT_MPst) |
                             category_flag(OT_H))) == 0) {
                        new_pos -= 1;
                    }
                }

                if (new_pos > start && new_pos - 1 < live && indic_is_halant(infos[new_pos - 1])) {
                    // If ZWJ or ZWNJ follow this halant, position is moved after
                    // it.
                    if (new_pos < end && new_pos < live && indic_is_joiner(infos[new_pos])) {
                        new_pos += 1;
                    }
                }

                {
                    const size_t old_pos = i;
                    buffer.merge_clusters(new_pos, old_pos + 1);
                    // `rotate_right(1)` over `new_pos..=old_pos`.
                    if (new_pos <= old_pos && old_pos < live) {
                        const GlyphInfo last = infos[old_pos];
                        for (size_t k = old_pos; k > new_pos; --k) infos[k] = infos[k - 1];
                        infos[new_pos] = last;
                    }
                    if (new_pos <= base && base < old_pos) {
                        // TODO: investigate (upstream's note).
                        base += 1;
                    }
                }
            }
            break;
        }
    }

    // Apply 'init' to the left matra if it is a word start.
    if (start < live && infos[start].get_indic_position() == POS_PRE_M) {
        unicode::GeneralCategory previous_category = unicode::GeneralCategory::SPACE_SEPARATOR;
        if (start != 0) {
            previous_category = infos[start - 1].general_category();
        } else if (buffer.context_len(0) != 0) {
            previous_category = unicode::char_ext::general_category(buffer.context(0, 0));
        }
        if (!previous_category.in_range_inclusive(unicode::GeneralCategory::FORMAT,
                                                  unicode::GeneralCategory::NON_SPACING_MARK)) {
            infos[start].mask |= indic_plan.mask_array[indic_feature::INIT];
        } else if (start != 0) {
            buffer.unsafe_to_break(start - 1, start + 1);
        }
    }

    return true;
}

} // namespace

/// Port of `final_reordering`: the pause after the basic features, which also
/// drops the Indic category and position variables.
std::optional<bool> final_reordering_indic(const ShapePlan& plan, const ShaperFont& font,
                                           Buffer& buffer) {
    if (buffer.is_empty()) return false;

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        if (!final_reordering_impl(plan, font, start, end, buffer)) buffer.index_failed();
        start = end;
        end = buffer.next_syllable(start);
    }

    return false;
}

} // namespace harfrust::ot
