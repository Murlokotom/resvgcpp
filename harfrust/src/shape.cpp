// Port of harfrust-0.16.1/src/shape.rs

#include "shape.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "aat/kern.hpp"
#include "aat/layout.hpp"
#include "aat/morx.hpp"
#include "aat/kerx.hpp"
#include "aat/trak.hpp"
#include "fallback.hpp"
#include "normalize.hpp"
#include "ot/gpos/mod.hpp"
#include "ot/gsub/mod.hpp"
#include "ot/shaper/mod.hpp"
#include "planner.hpp"
#include "saturating.hpp"
#include "tag.hpp"
#include "unicode/mod.hpp"

namespace harfrust {

namespace {

using unicode::GeneralCategory;

/// Port of `OtShapeContext`: the state one `shape()` call threads through its
/// passes.
struct OtShapeContext {
    const ShapePlan& plan;
    const ShaperFont& font;
    Buffer& buffer;
    const std::vector<Feature>& features;
    Direction target_direction = Direction::Invalid;
    std::optional<float> point_size;

    void glyph_h_advances() {
        if (buffer.len() == 0) return;
        const size_t n = std::min(buffer.len(), buffer.glyph_infos().size());
        auto& positions = buffer.glyph_positions_mut();
        for (size_t i = 0; i < n; ++i) {
            positions[i].x_advance = font.glyph_h_advance(buffer.glyph_infos()[i].glyph_id);
        }
    }

    /// Port of `shape_internal`.
    void shape_internal() {
        buffer.allocate_unicode_vars();

        set_unicode_props(plan.ot_map.get_global_mask());
        insert_dotted_circle();
        form_clusters();
        ensure_native_direction();

        // The shaper's preprocess hook.
        if (plan.shaper->preprocess_text != nullptr) {
            if (!plan.shaper->preprocess_text(plan, font, buffer)) buffer.index_failed();
        }

        substitute_pre();
        position();
        substitute_post();

        propagate_flags();

        buffer.deallocate_unicode_vars();
        buffer.set_direction(target_direction);
    }

    /// Port of `substitute_pre`.
    void substitute_pre() {
        substitute_default();
        buffer.allocate_gsubgpos_vars();
        substitute_plan();

        // A deleted glyph keeps its slot until every later pass has seen it, so
        // the removal happens after substitution - and after GPOS when GPOS runs.
        if (plan.apply_morx && plan.apply_gpos) aat::layout::remove_deleted_glyphs(buffer);
    }

    /// Port of `substitute_post`.
    void substitute_post() {
        if (plan.apply_morx && !plan.apply_gpos) aat::layout::remove_deleted_glyphs(buffer);

        deal_with_variation_selectors();
        hide_default_ignorables();

        if (plan.shaper->postprocess_glyphs != nullptr) {
            plan.shaper->postprocess_glyphs(plan, font, buffer);
        }
    }

    /// Port of `substitute_default`.
    void substitute_default() {
        rotate_chars();

        // Port of `buffer.allocate_var(NORMALIZER_GLYPH_INDEX_VAR)`: a named
        // member in the port.
        //
        // The shaper's `reorder_marks` hook is passed through to normalisation,
        // which runs it after sorting a mark run. Hebrew is the only ported
        // shaper with one.
        if (!normalize::normalize(plan, buffer, font).has_value()) buffer.index_failed();

        setup_masks();

        // This sits here because marks must be recategorised before the glyphs
        // are mapped.
        if (plan.fallback_mark_positioning) fallback::recategorize_marks(buffer);

        map_glyphs_fast();
        buffer.set_content_type(ContentType::Glyphs);
    }

    /// Port of `substitute_plan`.
    ///
    /// Two substitution engines: `morx` when the font has an AAT table and the
    /// run can use it, GSUB otherwise. The morx branch deliberately does *not*
    /// build the digest unless GPOS runs afterwards, because only the OT
    /// lookup-apply loop reads it.
    void substitute_plan() {
        if (plan.apply_morx) {
            ot::substitute_start(font, buffer);
            if (plan.fallback_glyph_classes) synthesize_glyph_classes();

            // Port of `aat::layout::substitute`: compile a map from this run's
            // features when there are any, else use the plan's.
            aat::AatMap aat_map;
            if (!features.empty()) {
                aat::AatMapBuilder builder(plan.language);
                for (const Feature& feature : features) {
                    builder.add_feature(*font.layout().aat, feature);
                }
                builder.compile(*font.layout().aat, aat_map,
                                [&](const aat::FeatureInfo&) {
                                    aat::compile_flags(*font.layout().aat, builder, aat_map);
                                });
            }
            const aat::AatMap& map = features.empty() ? plan.aat_map : aat_map;
            aat::apply_morx(plan, font.layout(), font.scale(), map, buffer);

            if (plan.apply_gpos) buffer.update_digest();
            return;
        }

        ot::substitute_start_with_digest(font, buffer);
        if (plan.fallback_glyph_classes) synthesize_glyph_classes();
        ot::substitute(plan, font, buffer);
    }

    /// Port of `position`.
    void position() {
        buffer.clear_positions();
        position_default();
        position_plan();

        if (is_backward(buffer.direction())) buffer.reverse();
        buffer.deallocate_gsubgpos_vars();
    }

    /// Port of `position_default`.
    void position_default() {
        if (is_horizontal(buffer.direction())) {
            glyph_h_advances();
        } else {
            auto [infos, positions] = buffer.infos_and_positions_mut();
            for (size_t i = 0; i < infos.size(); ++i) {
                GlyphPosition& pos = positions[i];
                const uint32_t glyph = infos[i].glyph_id;
                pos.y_advance = font.glyph_v_advance(glyph);
                // Port of `let (x, y) = self.font.glyph_v_origin(glyph)` and the
                // two subtractions: the horizontal origin is half the advance,
                // the vertical origin comes from the font.
                const int32_t x = font.glyph_h_advance(glyph) / 2;
                const int32_t y = font.glyph_v_origin_y(glyph);
                pos.x_offset = saturating_sub_i32(pos.x_offset, x);
                pos.y_offset = saturating_sub_i32(pos.y_offset, y);
            }
        }

        if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_SPACE_FALLBACK) != 0) {
            fallback::fallback_spaces(font, buffer);
        }
    }

    /// Port of `position_plan`.
    void position_plan() {
        const bool adjust_offsets_when_zeroing =
            plan.adjust_mark_positioning_when_zeroing && is_forward(buffer.direction());

        ot::position_start(buffer);

        if (plan.zero_marks && plan.shaper->zero_width_marks == ot::ZeroWidthMarks::ByGdefEarly) {
            zero_mark_widths_by_gdef(adjust_offsets_when_zeroing);
        }

        if (plan.apply_gpos) ot::position(plan, font, buffer);
        if (plan.apply_kerx) {
            aat::apply_kerx(plan, font.layout(), font.scale(), buffer);
        } else if (plan.apply_kern) {
            aat::apply_kern(plan, font.layout(), font.scale(), buffer);
        } else if (plan.apply_fallback_kern) {
            fallback::fallback_kern(buffer);
        }
        if (plan.apply_trak) {
            aat::apply_trak(plan, font.layout(), font.scale(), point_size, buffer);
        }

        if (plan.zero_marks && plan.shaper->zero_width_marks == ot::ZeroWidthMarks::ByGdefLate) {
            zero_mark_widths_by_gdef(adjust_offsets_when_zeroing);
        }

        ot::position_finish_advances(buffer);
        zero_width_default_ignorables();
        ot::position_finish_offsets(buffer);

        if (plan.fallback_mark_positioning) {
            fallback::position_marks(font, buffer, buffer.direction(), plan.script,
                                     adjust_offsets_when_zeroing);
        }
    }


    /// Port of `setup_masks`.
    void setup_masks() {
        setup_masks_fraction();
        // The shaper's `setup_masks`. Arabic runs the joining machine and gives
        // each glyph the mask of the form it took; that has to happen after
        // normalisation (the glyphs are mapped by then) and before the lookups.
        if (plan.shaper->setup_masks != nullptr) plan.shaper->setup_masks(plan, buffer);
        // Hangul's setup_masks needs the plan's ljmo/vjmo/tjmo masks; those are
        // read straight from the map, which is what it does.
        for (const Feature& feature : features) {
            if (!feature.is_global() && !plan.ot_map.is_global(feature.tag)) {
                const auto [mask, shift] = plan.ot_map.get_mask(feature.tag);
                buffer.set_masks(feature.value << shift, mask, feature.start, feature.end);
            }
        }
    }

    /// Port of `setup_masks_fraction`.
    void setup_masks_fraction() {
        if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_FRACTION_SLASH) == 0 ||
            !plan.has_frac) {
            return;
        }

        const ot::Mask pre_mask = is_forward(buffer.direction())
                                     ? (plan.numr_mask | plan.frac_mask)
                                     : (plan.frac_mask | plan.dnom_mask);
        const ot::Mask post_mask = is_forward(buffer.direction())
                                      ? (plan.frac_mask | plan.dnom_mask)
                                      : (plan.numr_mask | plan.frac_mask);

        const size_t len = buffer.len();
        size_t i = 0;
        while (i < len && i < buffer.glyph_infos().size()) {
            if (buffer.glyph_infos()[i].glyph_id == 0x2044) {  // FRACTION SLASH
                size_t start = i;
                while (start > 0 &&
                       buffer.glyph_infos()[start - 1].general_category() ==
                           GeneralCategory::DECIMAL_NUMBER) {
                    --start;
                }
                size_t end = i + 1;
                while (end < len && end < buffer.glyph_infos().size() &&
                       buffer.glyph_infos()[end].general_category() ==
                           GeneralCategory::DECIMAL_NUMBER) {
                    ++end;
                }

                if (start == i || end == i + 1) {
                    if (start == i) buffer.unsafe_to_concat(start, start + 1);
                    if (end == i + 1) buffer.unsafe_to_concat(end - 1, end);
                    ++i;
                    continue;
                }

                buffer.unsafe_to_break(start, end);
                auto& infos = buffer.glyph_infos_mut();
                for (size_t k = start; k < i; ++k) infos[k].mask |= pre_mask;
                infos[i].mask |= plan.frac_mask;
                for (size_t k = i + 1; k < end; ++k) infos[k].mask |= post_mask;
                i = end;
            } else {
                ++i;
            }
        }
    }

    /// Port of `set_unicode_props`.
    void set_unicode_props(ot::Mask global_mask) {
        const size_t len = buffer.len();
        auto& infos = buffer.glyph_infos_mut();

        size_t i = 0;
        while (i < len && i < infos.size()) {
            GlyphInfo& info = infos[i];
            info.mask = global_mask;
            info.init_unicode_props(buffer.scratch_flags_ref());

            if (info.glyph_id < 0x80) {
                ++i;
                continue;
            }

            const GeneralCategory gen_cat = info.general_category();
            if (gen_cat.is_letter() || gen_cat == GeneralCategory::SPACE_SEPARATOR) {
                ++i;
                continue;
            }

            if (gen_cat == GeneralCategory::MODIFIER_SYMBOL && info.glyph_id >= 0x1F3FB &&
                info.glyph_id <= 0x1F3FF) {
                info.set_continuation();
            } else if (i != 0 && info.glyph_id >= 0x1F1E6 && info.glyph_id <= 0x1F1FF) {
                const GlyphInfo& prev = infos[i - 1];
                if (prev.glyph_id >= 0x1F1E6 && prev.glyph_id <= 0x1F1FF &&
                    !prev.is_continuation()) {
                    info.set_continuation();
                }
            } else if (info.is_zwj()) {
                info.set_continuation();
                if (i + 1 < len && i + 1 < infos.size() &&
                    unicode::char_ext::is_emoji_extended_pictographic(infos[i + 1].glyph_id)) {
                    GlyphInfo& next = infos[i + 1];
                    next.mask = global_mask;
                    next.init_unicode_props(buffer.scratch_flags_ref());
                    next.set_continuation();
                    ++i;
                }
            } else if ((info.glyph_id >= 0xFF9E && info.glyph_id <= 0xFF9F) ||
                       (info.glyph_id >= 0xE0020 && info.glyph_id <= 0xE007F)) {
                info.set_continuation();
            } else if (info.glyph_id == 0x2044) {  // FRACTION SLASH
                buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_FRACTION_SLASH);
            }

            ++i;
        }
    }

    /// Port of `insert_dotted_circle`.
    void insert_dotted_circle() {
        const bool should_insert =
            (buffer.flags() & buffer_flags::DO_NOT_INSERT_DOTTED_CIRCLE) == 0 &&
            (buffer.flags() & buffer_flags::BOT) != 0 && buffer.context_len(0) == 0 &&
            !buffer.glyph_infos().empty() && buffer.glyph_infos().front().is_unicode_mark();

        if (!should_insert) return;
        const auto dotted = font.nominal_glyph(0x25CC);
        if (!dotted.has_value()) return;

        buffer.clear_output();
        const GlyphInfo* cur = buffer.cur(0);
        if (cur == nullptr) return;
        GlyphInfo info;
        info.glyph_id = 0x25CC;
        info.mask = cur->mask;
        info.cluster = cur->cluster;
        info.init_unicode_props(buffer.scratch_flags_ref());
        buffer.output_info(info);
        buffer.sync();
    }

    /// Port of `rotate_chars`.
    void rotate_chars() {
        if (is_backward(target_direction)) {
            for (GlyphInfo& info : buffer.info_slice_mut()) {
                if (const auto mirrored = unicode::mirroring_for(info.glyph_id);
                    mirrored.has_value()) {
                    if (font.nominal_glyph(*mirrored).has_value()) {
                        info.glyph_id = *mirrored;
                        continue;
                    }
                }
                info.mask |= plan.rtlm_mask;
            }
        }

        if (is_vertical(target_direction) && !plan.has_vert) {
            for (GlyphInfo& info : buffer.info_slice_mut()) {
                if (const auto rotated = unicode::char_ext::vertical(info.glyph_id);
                    rotated.has_value()) {
                    if (font.nominal_glyph(*rotated).has_value()) info.glyph_id = *rotated;
                }
            }
        }
    }

    /// Port of `form_clusters`.
    void form_clusters() {
        if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_CONTINUATIONS) == 0) return;

        const auto grapheme_group = [](const GlyphInfo& /*a*/, const GlyphInfo& b) {
            return b.is_continuation();
        };
        const size_t count = buffer.len();
        size_t start = 0;
        size_t end = count > 0 ? buffer.group_end(0, grapheme_group) : 0;
        while (start < count) {
            buffer.merge_grapheme_clusters(start, end);
            start = end;
            end = buffer.group_end(start, grapheme_group);
        }
    }

    /// Port of `ensure_native_direction`.
    void ensure_native_direction() {
        Direction dir = buffer.direction();
        Direction hor = buffer.script().has_value()
                            ? direction_from_script(*buffer.script()).value_or(Direction::Invalid)
                            : Direction::LeftToRight;
        if (!buffer.script().has_value()) hor = Direction::LeftToRight;

        if (hor == Direction::RightToLeft && dir == Direction::LeftToRight) {
            bool found_number = false;
            bool found_letter = false;
            bool found_ri = false;
            for (const GlyphInfo& info : buffer.glyph_infos()) {
                const GeneralCategory gc = info.general_category();
                if (gc == GeneralCategory::DECIMAL_NUMBER) {
                    found_number = true;
                } else if (gc.is_letter()) {
                    found_letter = true;
                    break;
                } else if (info.glyph_id >= 0x1F1E6 && info.glyph_id <= 0x1F1FF) {
                    found_ri = true;
                }
            }
            if ((found_number || found_ri) && !found_letter) hor = Direction::LeftToRight;
        }

        if ((is_horizontal(dir) && dir != hor && hor != Direction::Invalid) ||
            (is_vertical(dir) && dir != Direction::TopToBottom)) {
            buffer.reverse_graphemes();
            buffer.set_direction(reverse(buffer.direction()));
        }
    }

    /// Port of `map_glyphs_fast`.
    void map_glyphs_fast() {
        const size_t len = buffer.len();
        for (GlyphInfo& info : buffer.info_slice_mut()) {
            info.glyph_id = info.get_normalizer_glyph_index();
        }
        auto& out = buffer.out_info_mut();
        for (size_t i = 0; i < len && i < out.size(); ++i) {
            out[i].glyph_id = out[i].get_normalizer_glyph_index();
        }
    }

    /// Port of `synthesize_glyph_classes`.
    void synthesize_glyph_classes() {
        for (GlyphInfo& info : buffer.info_slice_mut()) {
            // Never mark default-ignorables as marks: a font without GDEF would
            // otherwise let a skip-marks lookup jump them.
            const uint16_t klass =
                (info.general_category() != GeneralCategory::NON_SPACING_MARK ||
                 info.is_default_ignorable())
                    ? glyph_props::BASE_GLYPH
                    : glyph_props::MARK;
            info.set_glyph_props(klass);
        }
    }

    /// Port of `zero_width_default_ignorables`.
    void zero_width_default_ignorables() {
        if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_DEFAULT_IGNORABLES) == 0) return;
        if ((buffer.flags() & buffer_flags::PRESERVE_DEFAULT_IGNORABLES) != 0) return;
        if ((buffer.flags() & buffer_flags::REMOVE_DEFAULT_IGNORABLES) != 0) return;

        const bool horizontal = is_horizontal(buffer.direction());
        auto [infos, positions] = buffer.infos_and_positions_mut();
        for (size_t i = 0; i < infos.size(); ++i) {
            if (infos[i].is_default_ignorable()) {
                positions[i].x_advance = 0;
                positions[i].y_advance = 0;
                if (horizontal) {
                    positions[i].x_offset = 0;
                } else {
                    positions[i].y_offset = 0;
                }
            }
        }
    }

    /// Port of `deal_with_variation_selectors`.
    void deal_with_variation_selectors() {
        if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_VARIATION_SELECTOR_FALLBACK) == 0) {
            return;
        }
        const auto nf = buffer.not_found_variation_selector_glyph();
        if (!nf.has_value()) return;

        auto [infos, positions] = buffer.infos_and_positions_mut();
        for (size_t i = 0; i < infos.size(); ++i) {
            if (!infos[i].is_variation_selector()) continue;
            infos[i].glyph_id = *nf;
            positions[i].x_advance = 0;
            positions[i].y_advance = 0;
            positions[i].x_offset = 0;
            positions[i].y_offset = 0;
            infos[i].set_variation_selector(false);
        }
    }

    /// Port of `zero_mark_widths_by_gdef`.
    void zero_mark_widths_by_gdef(bool adjust_offsets) {
        auto [infos, positions] = buffer.infos_and_positions_mut();
        for (size_t i = 0; i < infos.size(); ++i) {
            if (!infos[i].is_mark()) continue;
            if (adjust_offsets) {
                positions[i].x_offset =
                    saturating_sub_i32(positions[i].x_offset, positions[i].x_advance);
                positions[i].y_offset =
                    saturating_sub_i32(positions[i].y_offset, positions[i].y_advance);
            }
            positions[i].x_advance = 0;
            positions[i].y_advance = 0;
        }
    }

    /// Port of `hide_default_ignorables`.
    void hide_default_ignorables() {
        if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_DEFAULT_IGNORABLES) == 0) return;
        if ((buffer.flags() & buffer_flags::PRESERVE_DEFAULT_IGNORABLES) != 0) return;

        if ((buffer.flags() & buffer_flags::REMOVE_DEFAULT_IGNORABLES) == 0) {
            std::optional<uint32_t> invisible = buffer.invisible_glyph();
            if (!invisible.has_value()) invisible = font.nominal_glyph(uint32_t(' '));
            if (invisible.has_value()) {
                for (GlyphInfo& info : buffer.info_slice_mut()) {
                    if (info.is_default_ignorable()) info.glyph_id = *invisible;
                }
                return;
            }
        }

        buffer.delete_glyphs_inplace([](const GlyphInfo& info) { return info.is_default_ignorable(); });
    }

    /// Port of `propagate_flags`.
    void propagate_flags() {
        ot::Mask and_mask = GlyphFlags::DEFINED_BITS;
        if ((buffer.flags() & buffer_flags::PRODUCE_UNSAFE_TO_CONCAT) == 0) {
            and_mask &= ~GlyphFlags::UNSAFE_TO_CONCAT;
        }

        if ((buffer.flags() & buffer_flags::PRODUCE_SAFE_TO_INSERT_TATWEEL) == 0) {
            for_each_cluster([&](size_t start, size_t end) {
                auto& infos = buffer.glyph_infos_mut();
                if (end > infos.size()) return;
                if (end - start == 1) {
                    infos[start].mask &= and_mask;
                    return;
                }
                ot::Mask mask = 0;
                for (size_t i = start; i < end; ++i) mask |= infos[i].mask;
                mask &= and_mask;
                for (size_t i = start; i < end; ++i) infos[i].mask = mask;
            });
            return;
        }

        for_each_cluster([&](size_t start, size_t end) {
            auto& infos = buffer.glyph_infos_mut();
            if (end > infos.size()) return;
            ot::Mask mask = 0;
            for (size_t i = start; i < end; ++i) mask |= infos[i].mask;
            mask &= GlyphFlags::DEFINED_BITS;
            if ((mask & GlyphFlags::UNSAFE_TO_BREAK) != 0) {
                mask &= ~GlyphFlags::SAFE_TO_INSERT_TATWEEL;
            }
            if ((mask & GlyphFlags::SAFE_TO_INSERT_TATWEEL) != 0) {
                mask |= GlyphFlags::UNSAFE_TO_BREAK | GlyphFlags::UNSAFE_TO_CONCAT;
            }
            mask &= and_mask;
            for (size_t i = start; i < end; ++i) infos[i].mask = mask;
        });
    }

    /// Port of the `foreach_cluster!` walk: groups of glyphs sharing a cluster.
    template <typename Body>
    void for_each_cluster(Body body) {
        const size_t count = buffer.len();
        const auto cluster_group = [](const GlyphInfo& a, const GlyphInfo& b) {
            return a.cluster == b.cluster;
        };
        size_t start = 0;
        size_t end = count > 0 ? buffer.group_end(0, cluster_group) : 0;
        while (start < count) {
            body(start, end);
            start = end;
            end = buffer.group_end(start, cluster_group);
        }
    }
};

} // namespace

ShapeError shape(const ShaperFont& font, Buffer& buffer, const ShapeOptions& options) {
    if (buffer.content_type() == ContentType::Glyphs) return ShapeError::AlreadyShaped;

    const std::vector<Feature> no_features;
    const std::vector<Feature>& features =
        options.features != nullptr ? *options.features : no_features;

    if (options.plan != nullptr) {
        const ShapePlan& plan = *options.plan;
        if (buffer.direction() != plan.direction) return ShapeError::DirectionMismatch;
        const Script plan_script = plan.script.value_or(Script::UNKNOWN);
        const Script buffer_script = buffer.script().value_or(Script::UNKNOWN);
        if (!(buffer_script == plan_script)) return ShapeError::ScriptMismatch;

        buffer.enter();
        if (buffer.len() > 0) {
            OtShapeContext ctx{plan, font, buffer, features, buffer.direction(),
                               options.point_size};
            ctx.shape_internal();
        }
        buffer.leave();
        buffer.set_content_type(ContentType::Glyphs);
        return ShapeError::None;
    }

    if (buffer.direction() == Direction::Invalid) return ShapeError::DirectionUnset;

    ShapePlanner planner(font.layout(), buffer.direction(), buffer.script(),
                         buffer.language());
    planner.collect_features(features);
    const ShapePlan plan = planner.compile(features);

    buffer.enter();
    if (buffer.len() > 0) {
        OtShapeContext ctx{plan, font, buffer, features, buffer.direction(), options.point_size};
        ctx.shape_internal();
    }
    buffer.leave();
    buffer.set_content_type(ContentType::Glyphs);
    return ShapeError::None;
}

} // namespace harfrust
