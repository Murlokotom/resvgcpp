// Port of harfrust-0.16.1/src/ot/shaper/use_.rs
//
// The Universal Shaping Engine covers scripts that have an Indic-like structure
// but no dedicated shaper: a syllable is a base with optional reordering parts,
// and the parts are moved either in front of or just after the base. What makes
// USE different from Indic is that it does not compute a base by scanning
// backwards — the ragel machine already told it the syllable type, and the
// reordering is a fixed walk with one exception (a repha moves towards the end).
//
// The scanner is `use_machine.cpp`; it walks a filtered view of the buffer.

#include "ot/shaper/use.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

#include "buffer.hpp"
#include "ot/layout.hpp"
#include "buffer_glyph.hpp"
#include "normalize.hpp"
#include "ot/shaper/indic.hpp"
#include "ot/shaper/mod.hpp"
#include "ot/shaper/syllabic.hpp"
#include "ot/shaper/use_machine.hpp"
#include "ot/shaper/use_table.hpp"
#include "ot/shaper/vowel_constraints.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "script.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

namespace use_category = use_table::use_category;

using use_category::B;
using use_category::CS;
using use_category::GB;
using use_category::H;
using use_category::HVM;
using use_category::IS;
using use_category::R;
using use_category::Sk;
using use_category::VMPre;
using use_category::VPre;
using use_category::ZWNJ;

namespace {

/// Port of `BASIC_FEATURES`.
constexpr std::array<const char*, 7> BASIC_FEATURES = {
    "rkrf", "abvf", "blwf", "half", "pstf", "vatu", "cjct",
};

/// Port of `TOPOGRAPHICAL_FEATURES`, in `JoiningForm` order.
constexpr std::array<const char*, 4> TOPOGRAPHICAL_FEATURES = {
    "isol", "init", "medi", "fina",
};

/// Port of `OTHER_FEATURES`.
constexpr std::array<const char*, 5> OTHER_FEATURES = {
    "abvs", "blws", "haln", "pres", "psts",
};

/// Port of `POST_BASE_FLAGS`: the categories that count as post-base.
constexpr uint64_t category_flag64(uint32_t c) { return uint64_t(1) << c; }

constexpr uint64_t POST_BASE_FLAGS = category_flag64(use_category::FAbv) |
                                     category_flag64(use_category::FBlw) |
                                     category_flag64(use_category::FPst) |
                                     category_flag64(use_category::FMAbv) |
                                     category_flag64(use_category::FMBlw) |
                                     category_flag64(use_category::FMPst) |
                                     category_flag64(use_category::MAbv) |
                                     category_flag64(use_category::MBlw) |
                                     category_flag64(use_category::MPst) |
                                     category_flag64(use_category::MPre) |
                                     category_flag64(use_category::VAbv) |
                                     category_flag64(use_category::VBlw) |
                                     category_flag64(use_category::VPst) |
                                     category_flag64(use_category::VPre) |
                                     category_flag64(use_category::VMAbv) |
                                     category_flag64(use_category::VMBlw) |
                                     category_flag64(use_category::VMPst) |
                                     category_flag64(use_category::VMPre);

/// Port of `has_arabic_joining`: scripts with data in the Arabic table.
bool has_arabic_joining(Script script) {
    return script == Script::ADLAM || script == Script::ARABIC ||
           script == Script::CHORASMIAN || script == Script::HANIFI_ROHINGYA ||
           script == Script::MANDAIC || script == Script::MANICHAEAN ||
           script == Script::MONGOLIAN || script == Script::NKO ||
           script == Script::OLD_UYGHUR || script == Script::PHAGS_PA ||
           script == Script::PSALTER_PAHLAVI || script == Script::SOGDIAN ||
           script == Script::SYRIAC;
}

} // namespace

/// Port of `UniversalShapePlan`.
struct UniversalShapePlan {
    Mask rphf_mask = 0;
    /// Present when the script has Arabic joining; USE then reuses Arabic's
    /// joining masks.
    std::optional<ArabicShapePlan> arabic_plan;
};

namespace {

/// Port of `UniversalShapePlan::new`.
UniversalShapePlan make_universal_plan(const ShapePlan& plan) {
    UniversalShapePlan out;
    if (plan.script.has_value() && has_arabic_joining(*plan.script)) {
        // `arabic::data_create_arabic(plan)` returns the Arabic plan; the port
        // builds the same struct directly.
        out.arabic_plan = arabic_shape_plan_for(plan);
    }
    out.rphf_mask = plan.ot_map.get_1_mask(tag_from_bytes('r', 'p', 'h', 'f'));
    return out;
}

/// Port of `is_halant_use`.
bool is_halant_use(const GlyphInfo& info) {
    const uint8_t cat = info.get_use_category();
    return (cat == H || cat == HVM || cat == IS) && !info.ligated();
}

/// Port of `category_flag`.
constexpr uint32_t category_flag(uint32_t c) { return rb_flag_unsafe(c); }

} // namespace

std::shared_ptr<void> use_create_data(const ShapePlan& plan) {
    return std::make_shared<UniversalShapePlan>(make_universal_plan(plan));
}

namespace {

/// Port of `setup_rphf_mask`.
void setup_rphf_mask(const UniversalShapePlan& plan, Buffer& buffer) {
    const Mask mask = plan.rphf_mask;
    if (mask == 0) return;

    auto& infos = buffer.glyph_infos_mut();
    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        const size_t limit = (infos[start].get_use_category() == R)
                                 ? 1
                                 : std::min<size_t>(3, end - start);
        for (size_t i = start; i < start + limit && i < infos.size(); ++i) {
            infos[i].mask |= mask;
        }

        start = end;
        end = buffer.next_syllable(start);
    }
}

/// Port of `setup_topographical_masks`.
void setup_topographical_masks(const ShapePlan& plan, Buffer& buffer) {
    if (plan.data_as<UniversalShapePlan>().arabic_plan.has_value()) return;

    std::array<Mask, 4> masks{};
    Mask all_masks = 0;
    for (size_t i = 0; i < 4; ++i) {
        masks[i] = plan.ot_map.get_1_mask(indic_feature_tag(TOPOGRAPHICAL_FEATURES[i]));
        if (masks[i] == plan.ot_map.get_global_mask()) masks[i] = 0;
        all_masks |= masks[i];
    }

    if (all_masks == 0) return;

    const Mask other_masks = ~all_masks;

    auto& infos = buffer.glyph_infos_mut();
    size_t last_start = 0;
    std::optional<uint8_t> last_form;
    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        uint8_t syllable = uint8_t(infos[start].get_syllable() & 0x0F);

        // Generic bases can take marks but do not join neighbouring words.
        size_t base = start;
        const uint8_t base_cat = infos[base].get_use_category();
        if (base_cat == R || base_cat == CS) base += 1;
        if (base < end && base < infos.size() && infos[base].get_use_category() == GB) {
            syllable = uint8_t(use_machine::SyllableType::NonCluster);
        }

        if (syllable == uint8_t(use_machine::SyllableType::HieroglyphCluster) ||
            syllable == uint8_t(use_machine::SyllableType::NonCluster) ||
            syllable == uint8_t(use_machine::SyllableType::SymbolCluster)) {
            if (last_form.has_value()) buffer.unsafe_to_concat(last_start, end);
            last_form.reset();
        } else {
            const bool join = last_form.has_value() && (*last_form == 3 || *last_form == 0);
            buffer.unsafe_to_concat(last_start, end);

            if (join) {
                buffer.unsafe_to_break(last_start, end);
                // Fix up the previous syllable's form.
                const uint8_t form = (*last_form == 3) ? uint8_t(2) : uint8_t(1);
                for (size_t i = last_start; i < start && i < infos.size(); ++i) {
                    infos[i].mask = (infos[i].mask & other_masks) | masks[form];
                }
            }

            const uint8_t form = join ? uint8_t(3) : uint8_t(0);
            last_form = form;
            for (size_t i = start; i < end && i < infos.size(); ++i) {
                infos[i].mask = (infos[i].mask & other_masks) | masks[form];
            }
        }

        // A ZWNJ can be retained inside the preceding syllable.
        bool has_zwnj = false;
        for (size_t i = start; i < end && i < infos.size(); ++i) {
            if (infos[i].get_use_category() == ZWNJ) {
                has_zwnj = true;
                break;
            }
        }
        if (has_zwnj) last_form.reset();

        last_start = start;
        start = end;
        end = buffer.next_syllable(start);
    }
}

/// Port of `setup_syllables`.
std::optional<bool> setup_syllables_use(const ShapePlan& plan, const ShaperFont& /*font*/,
                                        Buffer& buffer) {
    use_machine::find_syllables(buffer);

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        record_syllable_cut(buffer, start, end);
        buffer.unsafe_to_break(start, end);
        start = end;
        end = buffer.next_syllable(start);
    }

    const UniversalShapePlan& universal_plan = plan.data_as<UniversalShapePlan>();
    setup_rphf_mask(universal_plan, buffer);
    setup_topographical_masks(plan, buffer);

    return false;
}

/// Port of `record_rphf`.
std::optional<bool> record_rphf(const ShapePlan& plan, const ShaperFont& /*font*/,
                                Buffer& buffer) {
    const Mask mask = plan.data_as<UniversalShapePlan>().rphf_mask;
    if (mask == 0) return false;

    auto& infos = buffer.glyph_infos_mut();
    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        for (size_t i = start; i < end && i < infos.size(); ++i) {
            if ((infos[i].mask & mask) == 0) break;
            if (infos[i].substituted()) {
                infos[i].set_use_category(R);
                break;
            }
        }

        start = end;
        end = buffer.next_syllable(start);
    }

    return false;
}

/// Port of `record_pref`.
std::optional<bool> record_pref(const ShapePlan& /*plan*/, const ShaperFont& /*font*/,
                                Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        // Mark a substituted pref as VPre: it behaves the same way.
        for (size_t i = start; i < end && i < infos.size(); ++i) {
            if (infos[i].substituted()) {
                infos[i].set_use_category(VPre);
                break;
            }
        }

        start = end;
        end = buffer.next_syllable(start);
    }

    return false;
}

/// Port of `reorder_syllable_use`.
void reorder_syllable_use(size_t start, size_t end, Buffer& buffer) {
    auto& infos = buffer.glyph_infos_mut();
    if (start >= infos.size()) return;

    const uint32_t syllable_type = uint32_t(infos[start].get_syllable() & 0x0F);
    // Only a few syllable types need reordering.
    const uint32_t reorder_types =
        category_flag(uint32_t(use_machine::SyllableType::ViramaTerminatedCluster)) |
        category_flag(uint32_t(use_machine::SyllableType::SakotTerminatedCluster)) |
        category_flag(uint32_t(use_machine::SyllableType::StandardCluster)) |
        category_flag(uint32_t(use_machine::SyllableType::SymbolCluster)) |
        category_flag(uint32_t(use_machine::SyllableType::BrokenCluster));
    if ((rb_flag_unsafe(syllable_type) & reorder_types) == 0) return;

    const size_t live = std::min({end, infos.size(), buffer.len()});

    // Move things forward: a repha goes towards the end, but before the first
    // post-base glyph.
    if (infos[start].get_use_category() == R && end - start > 1) {
        for (size_t i = start + 1; i < live; ++i) {
            const bool is_post_base_glyph =
                (category_flag64(infos[i].get_use_category()) & POST_BASE_FLAGS) != 0 ||
                is_halant_use(infos[i]);

            if (is_post_base_glyph || i == end - 1) {
                size_t target = i;
                if (is_post_base_glyph) target -= 1;

                buffer.merge_clusters(start, target + 1);
                infos = buffer.glyph_infos_mut();
                if (target < infos.size()) {
                    // `rotate_left(1)` over `start..=target`.
                    std::rotate(infos.begin() + static_cast<ptrdiff_t>(start),
                                infos.begin() + static_cast<ptrdiff_t>(start + 1),
                                infos.begin() + static_cast<ptrdiff_t>(target + 1));
                }
                break;
            }
        }
    }

    // Move things back: a pre-base vowel goes just before the current base.
    size_t j = start;
    for (size_t i = start; i < live; ++i) {
        const GlyphInfo& info = infos[i];
        const uint32_t flag = rb_flag_unsafe(info.get_use_category());
        if (is_halant_use(info)) {
            j = i + 1;
        } else if ((flag & (category_flag(VPre) | category_flag(VMPre))) != 0 &&
                   info.lig_comp() == 0 && j < i) {
            // Only move the first component of a MultipleSubst.
            buffer.merge_clusters(j, i + 1);
            infos = buffer.glyph_infos_mut();
            if (i < infos.size()) {
                std::rotate(infos.begin() + static_cast<ptrdiff_t>(j),
                            infos.begin() + static_cast<ptrdiff_t>(i),
                            infos.begin() + static_cast<ptrdiff_t>(i + 1));
            }
        }
    }
}

/// Port of `reorder_use`.
std::optional<bool> reorder_use(const ShapePlan& /*plan*/, const ShaperFont& font,
                                Buffer& buffer) {
    bool ret = false;

    if (insert_dotted_circles(font, buffer,
                              uint8_t(use_machine::SyllableType::BrokenCluster),
                              indic_category::OT_DOTTEDCIRCLE, std::nullopt, std::nullopt)
            .value_or(false)) {
        ret = true;
    }

    size_t start = 0;
    size_t end = buffer.next_syllable(0);
    while (start < buffer.len()) {
        reorder_syllable_use(start, end, buffer);
        start = end;
        end = buffer.next_syllable(start);
    }

    return ret;
}

} // namespace

/// Port of `preprocess_text`.
bool preprocess_text_use(const ShapePlan& /*plan*/, const ShaperFont& /*font*/, Buffer& buffer) {
    preprocess_text_vowel_constraints(buffer);
    return true;
}

/// Port of `compose`: keep split matras apart.
std::optional<uint32_t> compose_use(const normalize::NormalizeContext& /*ctx*/, uint32_t a,
                                    uint32_t b) {
    if (unicode::char_ext::general_category(a).is_mark()) return std::nullopt;
    return unicode::compose(a, b);
}

/// Port of `collect_features`.
void collect_features_use(void* planner_ptr) {
    using feature_flags::F_MANUAL_ZWJ;
    using feature_flags::F_NONE;
    using feature_flags::F_PER_SYLLABLE;

    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);

    // Do this before any lookups have been applied.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(setup_syllables_use));

    // Default glyph pre-processing group.
    planner.ot_map.enable_feature(tag_from_bytes('l', 'o', 'c', 'l'), F_PER_SYLLABLE, 1);
    planner.ot_map.enable_feature(tag_from_bytes('c', 'c', 'm', 'p'), F_PER_SYLLABLE, 1);
    planner.ot_map.enable_feature(tag_from_bytes('n', 'u', 'k', 't'), F_PER_SYLLABLE, 1);
    planner.ot_map.enable_feature(tag_from_bytes('a', 'k', 'h', 'n'),
                                  F_MANUAL_ZWJ | F_PER_SYLLABLE, 1);

    // Reordering group.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(clear_substitution_flags));
    planner.ot_map.add_feature(tag_from_bytes('r', 'p', 'h', 'f'),
                               F_MANUAL_ZWJ | F_PER_SYLLABLE, 1);
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(record_rphf));
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(clear_substitution_flags));
    planner.ot_map.enable_feature(tag_from_bytes('p', 'r', 'e', 'f'),
                                  F_MANUAL_ZWJ | F_PER_SYLLABLE, 1);
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(record_pref));

    // Orthographic unit shaping group.
    for (const char* feature : BASIC_FEATURES) {
        planner.ot_map.enable_feature(indic_feature_tag(feature),
                                      F_MANUAL_ZWJ | F_PER_SYLLABLE, 1);
    }

    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(reorder_use));
    // Don't need syllables anymore.
    planner.ot_map.add_gsub_pause(reinterpret_cast<void*>(syllabic_clear_var));

    // Topographical features.
    for (const char* feature : TOPOGRAPHICAL_FEATURES) {
        planner.ot_map.add_feature(indic_feature_tag(feature), F_NONE, 1);
    }
    planner.ot_map.add_gsub_pause(nullptr);

    // Standard typographic presentation.
    for (const char* feature : OTHER_FEATURES) {
        planner.ot_map.enable_feature(indic_feature_tag(feature), F_MANUAL_ZWJ, 1);
    }
}

/// Port of `setup_masks`.
void setup_masks_use(const ShapePlan& plan, Buffer& buffer) {
    const UniversalShapePlan& universal_plan = plan.data_as<UniversalShapePlan>();

    // Do this before allocating use_category().
    if (universal_plan.arabic_plan.has_value()) {
        setup_masks_arabic_inner(*universal_plan.arabic_plan, plan.script, buffer);
    }

    for (GlyphInfo& info : buffer.info_slice_mut()) {
        info.set_use_category(use_table::use_get_category(info.glyph_id));
    }
}

/// Port of `UNIVERSAL_SHAPER`.
const OtShaper UNIVERSAL_SHAPER{
    .collect_features = collect_features_use,
    .override_features = nullptr,
    .create_data = use_create_data,
    .preprocess_text = preprocess_text_use,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::ComposedDiacriticsNoShortCircuit,
    .decompose = nullptr,
    .compose = compose_use,
    .setup_masks = setup_masks_use,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::ByGdefEarly,
    .fallback_position = false,
};

} // namespace harfrust::ot
