// Port of harfrust-0.16.1/src/ot/apply.rs, part 2: the context's glyph
// rewriting helpers and nested-lookup recursion.

#include "ot/apply.hpp"

#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

ApplyContext::ApplyContext(LayoutTableKind table_index, const LayoutData& layout, Scale scale,
                           Buffer& buffer)
    : table_index(table_index),
      layout(layout),
      scale(scale),
      buffer(&buffer) {
    lookup_mask_ = 1;
    lookup_index = 0xFFFF;
    lookup_props = 0xFFFFFFFF;
    matcher_ = Matcher::new_(*this, false);
    context_matcher_ = Matcher::new_(*this, true);
}

bool ApplyContext::set_glyph_class(uint32_t glyph_id, uint16_t class_guess, bool ligature,
                                   bool component) {
    if (new_syllables.has_value()) {
        GlyphInfo* cur = buffer->cur_mut(0);
        if (!cur) return false;
        cur->set_syllable(*new_syllables);
    }

    GlyphInfo* cur = buffer->cur_mut(0);
    if (!cur) return false;
    uint16_t props = cur->get_glyph_props();

    props |= glyph_props::SUBSTITUTED;

    if (ligature) {
        props |= glyph_props::LIGATED;
        // In the only place that the MULTIPLIED bit is used, Uniscribe seems
        // to only care about the "last" transformation between Ligature and
        // Multiple substitutions. Ie. if you ligate, expand, and ligate again,
        // it forgives the multiplication and acts as if only ligation
        // happened. As such, clear MULTIPLIED bit.
        props &= uint16_t(~glyph_props::MULTIPLIED);
    }

    if (component) props |= glyph_props::MULTIPLIED;

    // A font without GSUB/GPOS/GDEF carries `EMPTY_OT_DATA`, whose
    // `has_glyph_classes()` is false; a hand-built `LayoutData` may hold null.
    const bool has_glyph_classes = layout.ot != nullptr && layout.ot->has_glyph_classes();

    if (has_glyph_classes) {
        props &= glyph_props::PRESERVE;
        cur->set_glyph_props(uint16_t(props | layout.ot->glyph_props(glyph_id)));
    } else if (class_guess != 0) {
        props &= glyph_props::PRESERVE;
        cur->set_glyph_props(uint16_t(props | class_guess));
    } else {
        cur->set_glyph_props(props);
    }
    return true;
}

void ApplyContext::replace_glyph(uint32_t glyph_id) {
    if (!set_glyph_class(glyph_id, 0, false, false)) buffer->index_failed();
    buffer->replace_glyph(glyph_id);
}

std::optional<bool> ApplyContext::replace_glyph_inplace(uint32_t glyph_id) {
    if (!set_glyph_class(glyph_id, 0, false, false)) buffer->index_failed();
    GlyphInfo* cur = buffer->cur_mut(0);
    if (!cur) return std::nullopt;
    cur->glyph_id = glyph_id;
    return true;
}

void ApplyContext::replace_glyph_with_ligature(uint32_t glyph_id, uint16_t class_guess) {
    if (!set_glyph_class(glyph_id, class_guess, true, false)) buffer->index_failed();
    buffer->replace_glyph(glyph_id);
}

void ApplyContext::output_glyph_for_component(uint32_t glyph_id, uint16_t class_guess) {
    if (!set_glyph_class(glyph_id, class_guess, false, true)) buffer->index_failed();
    buffer->output_glyph(glyph_id);
}

std::optional<bool> ApplyContext::recurse(uint16_t sub_lookup_index) {
    if (nesting_level_left == 0) {
        buffer->set_successful(false);
        return std::nullopt;
    }

    buffer->set_max_ops(buffer->max_ops() - 1);
    if (buffer->max_ops() < 0) {
        buffer->set_successful(false);
        return std::nullopt;
    }

    nesting_level_left -= 1;
    const uint32_t saved_props = lookup_props;
    const uint16_t saved_index = lookup_index;

    // The nested lookup never reads our match positions, so save them by
    // moving them out rather than copying. The replacement keeps the
    // `len >= 1` invariant (`match_input`'s count == 1 fast path writes
    // `match_positions[0]` without resizing).
    MatchPositions saved = std::move(match_positions);
    const size_t saved_len = match_positions_len;
    match_positions = MatchPositions(1, 0);

    lookup_index = sub_lookup_index;

    // Rust: `layout.ot.lookup(table_index, idx)` then `lookup.apply(self)`.
    // The port builds the cached lookup on demand; a lookup whose type is not
    // ported has no subtables and cannot apply, which is `None` here.
    std::optional<bool> applied = std::nullopt;
    if (table != nullptr) {
        // Port of the cached lookup resolution: the cache was built with a
        // budget derived from the table size. The port builds per recursion, so
        // it derives the same allowance each time; a hostile table is still
        // bounded, which is the property the budget exists for.
        Budget budget = Budget::for_table_bytes(table->data().size());
        if (auto lookup = build_lookup(*table, sub_lookup_index, is_subst, budget)) {
            lookup_props = lookup->props_bits();
            update_matchers();
            applied = lookup->apply(*this, false);
        }
    }

    lookup_props = saved_props;
    lookup_index = saved_index;
    update_matchers();
    match_positions = std::move(saved);
    match_positions_len = saved_len;
    nesting_level_left += 1;
    return applied;
}

} // namespace harfrust::ot
