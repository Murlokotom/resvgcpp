// Port of harfrust-0.16.1/src/ot/shaper/hangul.rs
//
// Hangul needs its own shaper because a syllable can be written three ways —
// precomposed (<LVT>), partially (<LV,T>) and fully decomposed (<L,V,T>) — and
// which one to use depends on what the font has. The rule is: precompose if the
// whole syllable has a glyph, otherwise fully decompose and hand the pieces to
// the ljmo/vjmo/tjmo features.

#include <array>
#include <cstdint>
#include <optional>

#include "buffer_glyph.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "planner.hpp"
#include "tag.hpp"
#include "shaper_font.hpp"

namespace harfrust::ot {

namespace {

/// Port of the `LJMO`/`VJMO`/`TJMO` feature selectors: which jamo class a glyph
/// is, stored in the shaper's `HANGUL_SHAPING_FEATURE_VAR`.
constexpr uint8_t LJMO = 1;
constexpr uint8_t VJMO = 2;
constexpr uint8_t TJMO = 3;

// The syllable arithmetic, the same constants `unicode/mod.cpp` uses for
// canonical (de)composition.
constexpr uint32_t L_BASE = 0x1100;
constexpr uint32_t V_BASE = 0x1161;
constexpr uint32_t T_BASE = 0x11A7;
constexpr uint32_t L_COUNT = 19;
constexpr uint32_t V_COUNT = 21;
constexpr uint32_t T_COUNT = 28;
constexpr uint32_t N_COUNT = V_COUNT * T_COUNT;
constexpr uint32_t S_COUNT = L_COUNT * N_COUNT;
constexpr uint32_t S_BASE = 0xAC00;

constexpr bool is_combining_l(uint32_t u) { return u >= L_BASE && u < L_BASE + L_COUNT; }
constexpr bool is_combining_v(uint32_t u) { return u >= V_BASE && u < V_BASE + V_COUNT; }
constexpr bool is_combining_t(uint32_t u) { return u > T_BASE && u < T_BASE + T_COUNT; }
constexpr bool is_combined_s(uint32_t u) { return u >= S_BASE && u < S_BASE + S_COUNT; }

constexpr bool is_l(uint32_t u) {
    return (u >= 0x1100 && u <= 0x115F) || (u >= 0xA960 && u <= 0xA97C);
}
constexpr bool is_v(uint32_t u) {
    return (u >= 0x1160 && u <= 0x11A7) || (u >= 0xD7B0 && u <= 0xD7C6);
}
constexpr bool is_t(uint32_t u) {
    return (u >= 0x11A8 && u <= 0x11FF) || (u >= 0xD7CB && u <= 0xD7FB);
}
constexpr bool is_hangul_tone(uint32_t u) { return u >= 0x302E && u <= 0x302F; }

/// Port of `is_zero_width_char`: whether the font maps the codepoint to a glyph
/// with a zero advance, which means it is designed to overstrike.
bool is_zero_width_char(const ShaperFont& font, uint32_t c) {
    const auto glyph = font.nominal_glyph(c);
    if (!glyph.has_value()) return false;
    return font.glyph_h_advance(*glyph) == 0;
}

} // namespace

/// Port of `preprocess_text_hangul`.
///
/// The port takes the plan out (Rust's `_` parameter) and the mask array stays
/// with `setup_masks`, which is where the plan is needed; the hangul feature
/// selectors are stored on `GlyphInfo` like the port's other buffer variables.
std::optional<bool> preprocess_text_hangul(Buffer& buffer, const ShaperFont& font) {
    // Only jamo are given a feature below; everything else must read as "none",
    // not whatever an earlier shaping of this buffer left in the shared
    // variable.
    for (auto& info : buffer.glyph_infos_mut()) info.set_hangul_shaping_feature(0);

    const bool insert_dotted_circle =
        (buffer.flags() & buffer_flags::DO_NOT_INSERT_DOTTED_CIRCLE) == 0;
    const bool has_dotted_circle = font.has_glyph(0x25CC);

    buffer.clear_output();
    // Extent of the most recently seen syllable; valid only if start < end.
    size_t start = 0;
    size_t end = 0;
    buffer.set_idx(0);

    while (buffer.idx() < buffer.len()) {
        const GlyphInfo* cur = buffer.cur(0);
        if (!cur) return std::nullopt;
        const uint32_t u = cur->glyph_id;
        const uint32_t c = cur->glyph_id;  // `as_codepoint` before mapping

        if (is_hangul_tone(u)) {
            if (start < end && end == buffer.out_len()) {
                // Tone mark follows a valid syllable: move it in front, unless
                // it is zero width.
                buffer.unsafe_to_break_from_outbuffer(start, buffer.idx());
                buffer.next_glyph();
                if (!is_zero_width_char(font, c)) {
                    buffer.merge_out_clusters(start, end + 1);
                    auto& out = buffer.out_info_mut();
                    if (start < out.size() && end < out.size()) {
                        // `rotate_right(1)` over `out[start..=end]`.
                        const GlyphInfo last = out[end];
                        for (size_t i = end; i > start; --i) out[i] = out[i - 1];
                        out[start] = last;
                    }
                }
            } else {
                // No valid syllable as base for the tone mark: try to insert a
                // dotted circle.
                if (insert_dotted_circle && has_dotted_circle) {
                    std::array<uint32_t, 2> chars{};
                    if (!is_zero_width_char(font, c)) {
                        chars[0] = u;
                        chars[1] = 0x25CC;
                    } else {
                        chars[0] = 0x25CC;
                        chars[1] = u;
                    }

                    buffer.replace_glyphs(1, 2, chars);
                    if (!buffer.allocation_successful()) break;
                    const size_t dotted_circle =
                        buffer.out_len() - (chars[0] == 0x25CC ? 2 : 1);
                    if (dotted_circle < buffer.out_info_mut().size()) {
                        auto& info = buffer.out_info_mut()[dotted_circle];
                        info.set_unicode_props(info.get_unicode_props());
                    }
                } else {
                    // No dotted circle available; leave the tone mark untouched.
                    buffer.next_glyph();
                }
            }

            start = buffer.out_len();
            end = buffer.out_len();
            continue;
        }

        // Remember the current position as a potential syllable start; it is
        // only used if `end` is later set past it.
        start = buffer.out_len();

        if (is_l(u) && buffer.idx() + 1 < buffer.len()) {
            const uint32_t l = u;
            const GlyphInfo* next = buffer.cur(1);
            if (!next) return std::nullopt;
            const uint32_t v = next->glyph_id;
            if (is_v(v)) {
                // Have <L,V> or <L,V,T>.
                uint32_t t = 0;
                uint32_t tindex = 0;
                if (buffer.idx() + 2 < buffer.len()) {
                    const GlyphInfo* after = buffer.cur(2);
                    if (!after) return std::nullopt;
                    t = after->glyph_id;
                    if (is_t(t)) {
                        // Only used if is_combining_t(t); otherwise invalid.
                        tindex = t - T_BASE;
                    } else {
                        t = 0;
                    }
                }

                const size_t offset = t != 0 ? 3 : 2;
                buffer.unsafe_to_break(buffer.idx(), buffer.idx() + offset);

                // See if the syllable can potentially be composed.
                if (is_combining_l(l) && is_combining_v(v) && (t == 0 || is_combining_t(t))) {
                    const uint32_t s = S_BASE + (l - L_BASE) * N_COUNT +
                                       (v - V_BASE) * T_COUNT + tindex;
                    if (font.has_glyph(s)) {
                        const size_t n = t != 0 ? 3 : 2;
                        buffer.replace_glyphs(n, 1, std::span<const uint32_t>(&s, 1));
                        end = start + 1;
                        continue;
                    }
                }

                // Did not compose: set the jamo features and advance past them.
                GlyphInfo* cur0 = buffer.cur_mut(0);
                if (!cur0) return std::nullopt;
                cur0->set_hangul_shaping_feature(LJMO);
                buffer.next_glyph();
                GlyphInfo* cur1 = buffer.cur_mut(0);
                if (!cur1) return std::nullopt;
                cur1->set_hangul_shaping_feature(VJMO);
                buffer.next_glyph();
                if (t != 0) {
                    GlyphInfo* cur2 = buffer.cur_mut(0);
                    if (!cur2) return std::nullopt;
                    cur2->set_hangul_shaping_feature(TJMO);
                    buffer.next_glyph();
                    end = start + 3;
                } else {
                    end = start + 2;
                }

                buffer.merge_out_grapheme_clusters(start, end);
                continue;
            }
        } else if (is_combined_s(u)) {
            // Have <LV>, <LVT>, or <LV,T>.
            const uint32_t s = u;
            const bool has_glyph = font.has_glyph(s);

            const uint32_t lindex = (s - S_BASE) / N_COUNT;
            const uint32_t nindex = (s - S_BASE) % N_COUNT;
            const uint32_t vindex = nindex / T_COUNT;
            const uint32_t tindex = nindex % T_COUNT;

            if (tindex == 0 && buffer.idx() + 1 < buffer.len()) {
                const GlyphInfo* next = buffer.cur(1);
                if (!next) return std::nullopt;
                if (is_combining_t(next->glyph_id)) {
                    // <LV,T>: try to combine.
                    const uint32_t new_tindex = next->glyph_id - T_BASE;
                    const uint32_t new_s = s + new_tindex;
                    if (font.has_glyph(new_s)) {
                        buffer.replace_glyphs(2, 1, std::span<const uint32_t>(&new_s, 1));
                        end = start + 1;
                        continue;
                    }
                    // Mark unsafe between LV and T.
                    buffer.unsafe_to_break(buffer.idx(), buffer.idx() + 2);
                }
            }

            // Otherwise decompose if the font lacks <LV>/<LVT>, or if there is a
            // non-combining <LV,T>. The combining <LV,T> was handled above.
            bool decompose = !has_glyph;
            if (!decompose && tindex == 0 && buffer.idx() + 1 < buffer.len()) {
                const GlyphInfo* next = buffer.cur(1);
                if (!next) return std::nullopt;
                if (is_t(next->glyph_id)) decompose = true;
            }

            if (decompose) {
                const std::array<uint32_t, 3> decomposed = {L_BASE + lindex, V_BASE + vindex,
                                                            T_BASE + tindex};
                if (font.has_glyph(decomposed[0]) && font.has_glyph(decomposed[1]) &&
                    (tindex == 0 || font.has_glyph(decomposed[2]))) {
                    size_t s_len = tindex != 0 ? 3 : 2;
                    buffer.replace_glyphs(1, s_len, std::span<const uint32_t>(
                                                       decomposed.data(), s_len));

                    // If an LV was decomposed because of a non-combining T, the
                    // T belongs to this syllable.
                    if (has_glyph && tindex == 0) {
                        buffer.next_glyph();
                        s_len += 1;
                    }

                    end = start + s_len;
                    auto& out = buffer.out_info_mut();
                    const std::array<uint8_t, 3> features = {LJMO, VJMO, TJMO};
                    for (size_t i = 0; i < features.size() && start + i < end &&
                                       start + i < out.size();
                         ++i) {
                        out[start + i].set_hangul_shaping_feature(features[i]);
                    }

                    buffer.merge_out_grapheme_clusters(start, end);
                    continue;
                } else if (tindex == 0 && buffer.idx() + 1 > buffer.len()) {
                    // Mark unsafe between LV and T.
                    buffer.unsafe_to_break(buffer.idx(), buffer.idx() + 2);
                }
            }

            if (has_glyph) {
                // Did not decompose the S, so just advance past it.
                end = start + 1;
                buffer.next_glyph();
                continue;
            }
        } else if (u == 0x25CC) {
            // An existing dotted circle is a placeholder base for a tone mark.
            end = start + 1;
        }

        // No recognizable syllable: leave `end <= start`, which prevents the
        // tone-mark reordering above.
        buffer.next_glyph();
    }

    buffer.sync();
    return true;
}

/// Port of `HangulShapePlan`.
struct HangulShapePlan {
    /// One mask per `hangul_shaping_feature`: NONE, LJMO, VJMO, TJMO.
    std::array<Mask, 4> mask_array{};
    Mask calt_mask = 0;
};

/// Port of `data_create_hangul`.
std::shared_ptr<void> hangul_create_data(const harfrust::ShapePlan& plan) {
    auto out = std::make_shared<HangulShapePlan>();
    out->mask_array[0] = 0;
    out->mask_array[1] = plan.ot_map.get_1_mask(harfrust::Tag::from_bytes("ljmo"));
    out->mask_array[2] = plan.ot_map.get_1_mask(harfrust::Tag::from_bytes("vjmo"));
    out->mask_array[3] = plan.ot_map.get_1_mask(harfrust::Tag::from_bytes("tjmo"));
    out->calt_mask = plan.ot_map.get_1_mask(harfrust::Tag::from_bytes("calt"));
    return out;
}

/// Port of `setup_masks_hangul`: give each glyph the mask of the jamo feature
/// `preprocess_text_hangul` assigned it, and keep `calt` away from jamo.
void setup_masks_hangul(const harfrust::ShapePlan& plan, Buffer& buffer) {
    const HangulShapePlan& hangul_plan = plan.data_as<HangulShapePlan>();
    auto& infos = buffer.glyph_infos_mut();
    for (auto& info : infos) {
        info.mask |= hangul_plan.mask_array[info.get_hangul_shaping_feature()];

        // Keep 'calt' away from jamo; see `override_features_hangul`.
        const uint32_t u = info.glyph_id;
        if (is_l(u) || is_v(u) || is_t(u)) info.mask &= ~hangul_plan.calt_mask;
    }
}

/// Port of `hangul.rs`'s `preprocess_text` hook.
bool preprocess_text_hangul_hook(const harfrust::ShapePlan& /*plan*/, const ShaperFont& font,
                                 Buffer& buffer) {
    return preprocess_text_hangul(buffer, font).has_value();
}

/// Port of `HANGUL_SHAPER`.
///
/// `preprocess_text` is dispatched from `shape()` because the hook needs the
/// font; everything else is the table field upstream has.
const OtShaper HANGUL_SHAPER{
    .collect_features = collect_features_hangul,
    .override_features = override_features_hangul,
    .create_data = hangul_create_data,
    .preprocess_text = preprocess_text_hangul_hook,
    .postprocess_glyphs = nullptr,
    // A Hangul syllable is already decomposed by this shaper, so Unicode
    // normalisation must not touch it.
    .normalization_preference = NormalizationMode::None,
    .setup_masks = setup_masks_hangul,
    .gpos_tag = std::nullopt,
    .reorder_marks = nullptr,
    .zero_width_marks = ZeroWidthMarks::None,
    .fallback_position = true,
};

/// Port of `collect_features_hangul`.
void collect_features_hangul(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);
    planner.ot_map.add_feature(Tag::from_bytes("ljmo"), feature_flags::F_NONE, 1);
    planner.ot_map.add_feature(Tag::from_bytes("vjmo"), feature_flags::F_NONE, 1);
    planner.ot_map.add_feature(Tag::from_bytes("tjmo"), feature_flags::F_NONE, 1);
}

/// Port of `override_features_hangul`.
///
/// Uniscribe does not apply `calt` for Hangul, and some fonts put every jamo
/// lookup in it. Rather than disabling `calt` for the whole run, a mask is
/// allocated and cleared on jamo only (in `setup_masks_hangul`), which keeps
/// jamo out of reach of those lookups while the rest of the run keeps `calt`.
void override_features_hangul(void* planner_ptr) {
    ShapePlanner& planner = *static_cast<ShapePlanner*>(planner_ptr);
    planner.ot_map.add_feature(Tag::from_bytes("calt"), feature_flags::F_NONE, 1);
}

} // namespace harfrust::ot
