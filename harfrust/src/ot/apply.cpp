// Port of harfrust-0.16.1/src/ot/apply.rs, part 1: matching glyph patterns.
//
// The code keeps upstream's structure and comments: this is where HarfBuzz's
// subtlest behaviour lives (ligature classification, skipped-run accounting,
// unsafe-to-break endpoints), and "tidying" it is how ports drift.

#include "ot/apply.hpp"

#include <algorithm>

namespace harfrust::ot {

// ---------------------------------------------------------------- predicates

bool match_glyph(GlyphInfo& info, uint32_t value) { return info.glyph_id == value; }

bool match_always(GlyphInfo& /*info*/, uint32_t /*value*/) { return true; }

Matcher Matcher::new_(const ApplyContext& ctx, bool context_match) {
    Matcher m;
    m.lookup_props = ctx.lookup_props;
    // Ignore ZWNJ if we are matching GPOS, or matching GSUB context and asked
    // to.
    m.ignore_zwnj =
        ctx.table_index == LayoutTableKind::Gpos || (context_match && ctx.auto_zwnj);
    // Ignore ZWJ if we are matching context, or asked to.
    m.ignore_zwj = context_match || ctx.auto_zwj;
    // Ignore hidden glyphs (like CGJ) during GPOS.
    m.ignore_hidden = ctx.table_index == LayoutTableKind::Gpos;
    m.mask = context_match ? UINT32_MAX : ctx.lookup_mask();
    // Per-syllable matching is only for GSUB.
    m.per_syllable = ctx.table_index == LayoutTableKind::Gsub && ctx.per_syllable;
    return m;
}

MaySkip Matcher::may_skip(const OtData& ot, const GlyphInfo& info,
                          uint32_t lookup_props) const {
    if (!check_glyph_property(ot, info, lookup_props)) return MaySkip::Yes;

    if (info.is_default_ignorable() && (ignore_zwnj || !info.is_zwnj()) &&
        (ignore_zwj || !info.is_zwj()) && (ignore_hidden || !info.is_hidden())) {
        return MaySkip::Maybe;
    }

    return MaySkip::No;
}

MatchResult match_info(const Matcher& matcher, GlyphInfo& info, const OtData& ot,
                       uint32_t lookup_props, uint32_t glyph_data, const MatchFn* match_func,
                       uint8_t syllable) {
    // Do not skip glyphs from another syllable.
    if (matcher.per_syllable && syllable != 0 && syllable != info.get_syllable()) {
        return MatchResult::NotMatch;
    }

    const MaySkip skip = matcher.may_skip(ot, info, lookup_props);

    if (skip == MaySkip::Yes) return MatchResult::Skip;

    const MayMatch match = matcher.may_match(info, glyph_data, match_func);

    if (match == MayMatch::Yes || (match == MayMatch::Maybe && skip == MaySkip::No)) {
        return MatchResult::Match;
    }

    if (skip == MaySkip::No) return MatchResult::NotMatch;

    return MatchResult::Skip;
}

namespace {

/// Port of `match_properties_mark`.
bool match_properties_mark(const OtData& ot, const GlyphInfo& info, uint16_t glyph_props,
                           uint32_t match_props) {
    // If using mark filtering sets, the high short of match_props has the set
    // index.
    if ((uint16_t(match_props) & lookup_flags::USE_MARK_FILTERING_SET) != 0) {
        const auto set_index = uint16_t(match_props >> 16);
        return ot.is_mark_glyph(info.glyph_id, set_index);
    }

    // The second byte of match_props has the meaning "ignore marks of
    // attachment type different than the attachment type specified."
    if ((uint16_t(match_props) & lookup_flags::MARK_ATTACHMENT_TYPE_MASK) != 0) {
        return (uint16_t(match_props) & lookup_flags::MARK_ATTACHMENT_TYPE_MASK) ==
               (glyph_props & lookup_flags::MARK_ATTACHMENT_TYPE_MASK);
    }

    return true;
}

} // namespace

bool check_glyph_property(const OtData& ot, const GlyphInfo& info, uint32_t match_props) {
    const uint16_t glyph_props = info.get_glyph_props();

    // Not covered, if, for example, glyph class is ligature and match_props
    // includes LookupFlags::IgnoreLigatures.
    if ((glyph_props & uint16_t(match_props) & lookup_flags::IGNORE_FLAGS) != 0) {
        return false;
    }

    if ((glyph_props & glyph_props::MARK) != 0) {
        return match_properties_mark(ot, info, glyph_props, match_props);
    }

    return true;
}

void spend_skip_ops(Buffer& buffer, size_t count) {
    // A work-budget unit stands for roughly a hundred nanoseconds of shaping;
    // skipping a glyph costs a few. Charge the run accordingly; short runs are
    // free.
    const size_t scaled = count / 32;
    if (scaled <= size_t(INT32_MAX)) {
        buffer.spend_ops(scaled);
    } else {
        // `spend_ops` clamps to i32::MAX, but a run can be longer after GSUB
        // expansion, so subtract in a wider type. Any count beyond i64::MAX
        // saturates the final i32 for every initial budget.
        const int64_t wide = scaled > size_t(INT64_MAX) ? INT64_MAX : int64_t(scaled);
        const int64_t remaining = std::max(int64_t(INT32_MIN),
                                           int64_t(buffer.max_ops()) - wide);
        buffer.set_max_ops(int32_t(remaining));
        buffer.set_successful(buffer.allocation_successful() && buffer.max_ops() >= 0);
    }
}

// ---------------------------------------------------------- SkippingIterator

SkippingIterator::SkippingIterator(ApplyContext& ctx, bool context_match, MatchFn match_fn)
    : buffer(*ctx.buffer),
      ot_(ctx.layout.ot),
      match_func_(std::move(match_fn)) {
    matcher_ = context_match ? &ctx.context_matcher() : &ctx.matcher();
    match_positions_ = &ctx.match_positions;
    buf_len_ = buffer.len();
    buf_idx_ = 0;
    lookup_props_ = matcher_->lookup_props;
    syllable_ = 0;
}

bool SkippingIterator::next_with_data(std::optional<size_t*> unsafe_to, uint32_t glyph_data) {
    if (buf_idx_ < buf_len_ - (buf_len_ > 0 ? 1 : 0)) {
        const size_t start = buf_idx_;
        buf_idx_ += 1;
        switch (match_at(buf_idx_, glyph_data)) {
            case MatchResult::Match: return true;
            case MatchResult::NotMatch:
                if (unsafe_to) **unsafe_to = buf_idx_ + 1;
                return false;
            case MatchResult::Skip: return next_slow(start, unsafe_to, glyph_data);
        }
    }
    if (unsafe_to) **unsafe_to = buf_idx_ + 1;
    return false;
}

bool SkippingIterator::next_slow(size_t start, std::optional<size_t*> unsafe_to,
                                 uint32_t glyph_data) {
    const size_t stop = buf_len_ > 0 ? buf_len_ - 1 : 0;
    while (buf_idx_ < stop) {
        buf_idx_ += 1;
        switch (match_at(buf_idx_, glyph_data)) {
            case MatchResult::Match:
                spend_skip_ops(buffer, buf_idx_ - start - 1);
                return true;
            case MatchResult::NotMatch:
                spend_skip_ops(buffer, buf_idx_ - start - 1);
                if (unsafe_to) **unsafe_to = buf_idx_ + 1;
                return false;
            case MatchResult::Skip: continue;
        }
    }
    spend_skip_ops(buffer, buf_idx_ - start);
    if (unsafe_to) **unsafe_to = buf_idx_ + 1;
    return false;
}

bool SkippingIterator::prev_with_data(std::optional<size_t*> unsafe_from, uint32_t glyph_data) {
    if (buf_idx_ > 0) {
        const size_t start = buf_idx_;
        buf_idx_ -= 1;
        switch (match_back_at(buf_idx_, glyph_data)) {
            case MatchResult::Match: return true;
            case MatchResult::NotMatch:
                if (unsafe_from) **unsafe_from = std::max<size_t>(buf_idx_, 1) - 1;
                return false;
            case MatchResult::Skip: return prev_slow(start, unsafe_from, glyph_data);
        }
    }
    if (unsafe_from) **unsafe_from = 0;
    return false;
}

bool SkippingIterator::prev_slow(size_t start, std::optional<size_t*> unsafe_from,
                                 uint32_t glyph_data) {
    while (buf_idx_ > 0) {
        buf_idx_ -= 1;
        switch (match_back_at(buf_idx_, glyph_data)) {
            case MatchResult::Match:
                spend_skip_ops(buffer, start - buf_idx_ - 1);
                return true;
            case MatchResult::NotMatch:
                spend_skip_ops(buffer, start - buf_idx_ - 1);
                if (unsafe_from) **unsafe_from = std::max<size_t>(buf_idx_, 1) - 1;
                return false;
            case MatchResult::Skip: continue;
        }
    }
    spend_skip_ops(buffer, start - buf_idx_);
    if (unsafe_from) **unsafe_from = 0;
    return false;
}

MatchResult SkippingIterator::match_at(size_t idx, uint32_t glyph_data) {
    if (idx >= buffer.glyph_infos().size()) return MatchResult::NotMatch;
    GlyphInfo& info = buffer.glyph_infos_mut()[idx];
    return match_info(*matcher_, info, *ot_, lookup_props_, glyph_data,
                      match_func_ ? &match_func_ : nullptr, syllable_);
}

MatchResult SkippingIterator::match_back_at(size_t idx, uint32_t glyph_data) {
    // A position outside the output ends the search without charging it.
    if (idx >= buffer.out_info_mut().size()) return MatchResult::NotMatch;
    GlyphInfo& info = buffer.out_info_mut()[idx];
    return match_info(*matcher_, info, *ot_, lookup_props_, glyph_data,
                      match_func_ ? &match_func_ : nullptr, syllable_);
}

std::optional<bool> SkippingIterator::reset(size_t start_index) {
    buf_idx_ = start_index;
    buf_len_ = buffer.len();
    const GlyphInfo* cur = buffer.cur(0);
    if (!cur) return std::nullopt;
    syllable_ = cur->get_syllable();
    return true;
}

std::optional<bool> SkippingIterator::reset_back(size_t start_index) {
    buf_idx_ = start_index;
    const GlyphInfo* cur = buffer.cur(0);
    if (!cur) return std::nullopt;
    syllable_ = cur->get_syllable();
    return true;
}

// ------------------------------------------------------------------ matching

std::optional<bool> match_input(ApplyContext& ctx, std::span<const uint32_t> input,
                                const MatchFn* match_func, size_t& end_position,
                                uint8_t* p_total_component_count) {
    // This is perhaps the trickiest part of OpenType...  Remarks:
    //
    // - If all components of the ligature were marks, we call this a mark
    //   ligature.
    //
    // - If there is no GDEF, and the ligature is NOT a mark ligature, we
    //   categorize it as a ligature glyph.
    //
    // - Ligatures cannot be formed across glyphs attached to different
    //   components of previous ligatures.
    enum class Ligbase { NotChecked, MayNotSkip, MaySkip };

    const size_t count = input.size() + 1;

    if (count == 1) {
        end_position = ctx.buffer->idx() + 1;
        ctx.match_positions_len = 1;
        ctx.match_positions[0] = static_cast<uint32_t>(ctx.buffer->idx());
        if (p_total_component_count) {
            const GlyphInfo* cur0 = ctx.buffer->cur(0);
            if (!cur0) return std::nullopt;
            *p_total_component_count = cur0->lig_num_comps();
        }
        return true;
    }

    if (count > MAX_CONTEXT_LENGTH) return false;
    ctx.match_positions_len = count;

    SkippingIterator iter(ctx, false, match_func ? *match_func : MatchFn{match_always});
    if (!iter.reset(iter.buffer.idx()).has_value()) iter.buffer.index_failed();

    const GlyphInfo* first_ptr = iter.buffer.cur(0);
    if (!first_ptr) return std::nullopt;
    const GlyphInfo first = *first_ptr;
    const uint8_t first_lig_id = first.lig_id();
    const uint8_t first_lig_comp = first.lig_comp();
    int total_component_count = 0;
    Ligbase ligbase = Ligbase::NotChecked;

    for (size_t index = 0; index < input.size(); ++index) {
        const uint32_t glyph_data = input[index];
        size_t unsafe_to = 0;
        if (!iter.next_with_data(&unsafe_to, glyph_data)) {
            end_position = unsafe_to;
            return false;
        }

        iter.set_match_position(index + 1, iter.index());

        const GlyphInfo* this_ptr =
            iter.index() < iter.buffer.glyph_infos().size() ? &iter.buffer.glyph_infos()[iter.index()]
                                                            : nullptr;
        if (!this_ptr) return false;
        const GlyphInfo this_info = *this_ptr;
        const uint8_t this_lig_id = this_info.lig_id();
        const uint8_t this_lig_comp = this_info.lig_comp();

        if (first_lig_id != 0 && first_lig_comp != 0) {
            // If first component was attached to a previous ligature
            // component, all subsequent components should be attached to the
            // same ligature component, otherwise we shouldn't ligate them...
            if (first_lig_id != this_lig_id || first_lig_comp != this_lig_comp) {
                // ...unless, we are attached to a base ligature and that base
                // ligature is ignorable.
                if (ligbase == Ligbase::NotChecked) {
                    const auto& out = iter.buffer.out_info();
                    size_t j = iter.buffer.out_len();
                    bool found = false;
                    while (j != 0 && j - 1 < out.size()) {
                        const GlyphInfo& info = out[j - 1];
                        if (info.lig_id() != first_lig_id) break;
                        --j;
                        if (info.lig_comp() == 0) {
                            found = true;
                            break;
                        }
                    }

                    // Charge the walk; it repeats for every match attempt.
                    iter.buffer.spend_ops(iter.buffer.out_len() - j);
                    const auto& out2 = iter.buffer.out_info();

                    ligbase = (found && j < out2.size() &&
                               iter.may_skip(out2[j]) == MaySkip::Yes)
                                  ? Ligbase::MaySkip
                                  : Ligbase::MayNotSkip;
                }

                if (ligbase == Ligbase::MayNotSkip) return false;
            }
        } else {
            // If first component was NOT attached to a previous ligature
            // component, all subsequent components should also NOT be attached
            // to any ligature component, unless they are attached to the first
            // component itself!
            if (this_lig_id != 0 && this_lig_comp != 0 && this_lig_id != first_lig_id) {
                return false;
            }
        }

        total_component_count += this_info.lig_num_comps_in_ligation();
    }

    end_position = iter.index() + 1;

    if (p_total_component_count) {
        total_component_count += first.lig_num_comps();
        *p_total_component_count = static_cast<uint8_t>(total_component_count);
    }

    ctx.match_positions[0] = static_cast<uint32_t>(iter.buffer.idx());

    return true;
}

bool match_backtrack(ApplyContext& ctx, std::span<const uint32_t> backtrack,
                     const MatchFn* match_func, size_t& match_start) {
    if (backtrack.empty()) {
        match_start = ctx.buffer->backtrack_len();
        return true;
    }

    SkippingIterator iter(ctx, true, match_func ? *match_func : MatchFn{match_always});
    if (!iter.reset_back(iter.buffer.backtrack_len()).has_value()) iter.buffer.index_failed();

    for (uint32_t glyph_data : backtrack) {
        size_t unsafe_from = 0;
        if (!iter.prev_with_data(&unsafe_from, glyph_data)) {
            match_start = unsafe_from;
            return false;
        }
    }

    match_start = iter.index();
    return true;
}

bool match_lookahead(ApplyContext& ctx, std::span<const uint32_t> lookahead,
                     const MatchFn* match_func, size_t start_index, size_t& end_index) {
    if (lookahead.empty()) {
        end_index = start_index;
        return true;
    }

    // The function should always be called with a non-zero starting index,
    // c.f. https://github.com/harfbuzz/rustybuzz/issues/142
    SkippingIterator iter(ctx, true, match_func ? *match_func : MatchFn{match_always});
    if (!iter.reset(start_index - 1).has_value()) iter.buffer.index_failed();

    for (uint32_t glyph_data : lookahead) {
        size_t unsafe_to = 0;
        if (!iter.next_with_data(&unsafe_to, glyph_data)) {
            end_index = unsafe_to;
            return false;
        }
    }

    end_index = iter.index() + 1;
    return true;
}

} // namespace harfrust::ot
