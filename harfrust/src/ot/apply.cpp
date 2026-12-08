// Port of harfrust-0.16.1/src/ot/apply.rs, part 1: matching glyph patterns.
//
// The code keeps upstream's structure and comments: this is where HarfBuzz's
// subtlest behaviour lives (ligature classification, skipped-run accounting,
// unsafe-to-break endpoints), and "tidying" it is how ports drift.

#include "ot/apply.hpp"

#include <cstdio>
#include <cstdlib>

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

// ------------------------------------------------------------ apply_lookup

void apply_lookup(ApplyContext& ctx, size_t input_len, size_t match_end,
                  std::span<const SequenceLookupRecord> lookups) {
    size_t count = input_len + 1;

    // All positions are distance from beginning of *output* buffer. Adjust.
    int64_t end = [&]() {
        const size_t backtrack_len = ctx.buffer->backtrack_len();
        const int64_t delta = int64_t(backtrack_len) - int64_t(ctx.buffer->idx());

        // Convert positions to new indexing.
        for (size_t j = 0; j < count; ++j) {
            ctx.match_positions[j] = uint32_t(int64_t(ctx.match_positions[j]) + delta);
        }

        return int64_t(backtrack_len) + int64_t(match_end) - int64_t(ctx.buffer->idx());
    }();

    for (const SequenceLookupRecord& record : lookups) {
        if (!ctx.buffer->allocation_successful()) break;

        // A record that recurses is charged by recurse(); the ones skipped
        // below are charged here, as a rule can carry up to 65535 of them.
        const size_t idx = record.sequence_index;
        if (idx >= count) {
            ctx.buffer->charge_ops(1);
            continue;
        }

        const size_t orig_len = ctx.buffer->backtrack_len() + ctx.buffer->lookahead_len();

        // This can happen if earlier recursed lookups deleted many entries.
        if (size_t(ctx.match_positions[idx]) >= orig_len) {
            ctx.buffer->charge_ops(1);
            continue;
        }

        if (!ctx.buffer->move_to(size_t(ctx.match_positions[idx]))) break;

        if (ctx.buffer->max_ops() <= 0) break;

        const auto applied = ctx.recurse(record.lookup_list_index);
        if (!applied.has_value() || !*applied) continue;

        const size_t new_len = ctx.buffer->backtrack_len() + ctx.buffer->lookahead_len();
        int64_t delta = int64_t(new_len) - int64_t(orig_len);
        if (delta == 0) continue;

        // Recursed lookup changed buffer len. Adjust.
        //
        // TODO (upstream): if the buffer length decreased by n, it is assumed
        // that n match positions after the current one were removed. The
        // decrease case can be improved; see the long comment in apply.rs.
        end += delta;
        if (end < int64_t(ctx.match_positions[idx])) {
            // End might end up being smaller than match_positions[idx] if the
            // recursed lookup removed many items. Just never rewind end beyond
            // the start of the current position, since that is not possible in
            // the recursed lookup. Also adjust delta as such.
            //
            // https://bugs.chromium.org/p/chromium/issues/detail?id=659496
            // https://github.com/harfbuzz/harfbuzz/issues/1611
            delta += int64_t(ctx.match_positions[idx]) - end;
            end = int64_t(ctx.match_positions[idx]);
        }

        // next now is the position after the recursed lookup.
        int64_t next = int64_t(idx) + 1;

        if (delta > 0) {
            if (size_t(delta) + count > MAX_CONTEXT_LENGTH) break;

            if (size_t(delta) + count > ctx.match_positions.size()) {
                ctx.match_positions.resize(size_t(delta) + count, 0);
            }
        } else {
            // NOTE: delta is non-positive.
            delta = std::max(delta, next - int64_t(count));
            next = next - delta;
        }

        // Shift!
        // `copy_within(next..count, next + delta)`, done by hand because the
        // ranges overlap and can be in either direction.
        {
            const int64_t src_start = next;
            const int64_t src_end = int64_t(count);
            const int64_t dst_start = next + delta;
            if (src_end > src_start) {
                const int64_t n = src_end - src_start;
                if (delta >= 0) {
                    for (int64_t i = n - 1; i >= 0; --i) {
                        ctx.match_positions[size_t(dst_start + i)] =
                            ctx.match_positions[size_t(src_start + i)];
                    }
                } else {
                    for (int64_t i = 0; i < n; ++i) {
                        ctx.match_positions[size_t(dst_start + i)] =
                            ctx.match_positions[size_t(src_start + i)];
                    }
                }
            }
        }
        next = next + delta;
        count = size_t(int64_t(count) + delta);
        ctx.match_positions_len = count;

        // Fill in new entries.
        for (int64_t j = int64_t(idx) + 1; j < next; ++j) {
            ctx.match_positions[size_t(j)] = ctx.match_positions[size_t(j - 1)] + 1;
        }

        // And fixup the rest.
        while (next < int64_t(count)) {
            ctx.match_positions[size_t(next)] =
                uint32_t(int64_t(ctx.match_positions[size_t(next)]) + delta);
            next += 1;
        }
    }

    ctx.buffer->move_to(size_t(end));
}

// ------------------------------------------------------------ ligate_input

std::optional<bool> ligate_input(ApplyContext& ctx, size_t count, size_t match_end,
                                 uint8_t total_component_count, uint32_t lig_glyph) {
    // - If a base and one or more marks ligate, consider that as a base, NOT
    //   ligature, such that all following marks can still attach to it.
    //   https://github.com/harfbuzz/harfbuzz/issues/1109
    //
    // - If all components of the ligature were marks, we call this a mark
    //   ligature. If it *is* a mark ligature, we don't allocate a new ligature
    //   id, and leave the ligature to keep its old ligature id. This will allow
    //   it to attach to a base ligature in GPOS.
    //
    // - If a ligature is formed of components that are also ligatures
    //   themselves, marks attached to *their* components must be moved to the
    //   new ligature's component positions.

    // Classify the matched glyphs before touching the buffer, so a bad match
    // position leaves it unchanged.
    const auto& info = ctx.buffer->glyph_infos();
    if (size_t(ctx.match_positions[0]) >= info.size()) return std::nullopt;
    const GlyphInfo first_info = info[size_t(ctx.match_positions[0])];
    bool is_base_ligature = first_info.is_base_glyph();
    bool is_mark_ligature = first_info.is_mark();
    for (size_t i = 1; i < count; ++i) {
        const size_t at = size_t(ctx.match_positions[i]);
        if (at >= info.size()) return std::nullopt;
        if (!info[at].is_mark()) {
            is_base_ligature = false;
            is_mark_ligature = false;
        }
    }

    ctx.buffer->merge_clusters(ctx.buffer->idx(), match_end);

    const bool is_ligature = !is_base_ligature && !is_mark_ligature;
    const uint16_t glyph_class = is_ligature ? glyph_props::LIGATURE : 0;
    const uint8_t lig_id = is_ligature ? ctx.buffer->allocate_lig_id() : 0;

    GlyphInfo* first = ctx.buffer->cur_mut(0);
    if (!first) return std::nullopt;
    uint8_t last_lig_id = first->lig_id();
    uint8_t last_num_comps = first->lig_num_comps();
    uint8_t comps_so_far = last_num_comps;

    if (is_ligature) {
        first->set_lig_props_for_ligature(lig_id, total_component_count);
        if (first->general_category() == unicode::GeneralCategory::NON_SPACING_MARK) {
            first->set_general_category(unicode::GeneralCategory::OTHER_LETTER);
        }
    }

    ctx.replace_glyph_with_ligature(lig_glyph, glyph_class);

    for (size_t i = 1; i < count; ++i) {
        while (ctx.buffer->idx() < size_t(ctx.match_positions[i]) &&
               ctx.buffer->allocation_successful()) {
            if (is_ligature) {
                GlyphInfo* cur = ctx.buffer->cur_mut(0);
                if (!cur) return std::nullopt;
                uint8_t this_comp = cur->lig_comp();
                if (this_comp == 0) this_comp = last_num_comps;
                // Avoid the potential for a wrap-around bug when subtracting
                // from an unsigned integer,
                // c.f. https://github.com/harfbuzz/rustybuzz/issues/142
                const uint8_t new_lig_comp =
                    uint8_t(comps_so_far - last_num_comps +
                            std::min<uint8_t>(this_comp, last_num_comps));
                cur->set_lig_props_for_mark(lig_id, new_lig_comp);
            }
            ctx.buffer->next_glyph();
        }

        const GlyphInfo* cur = ctx.buffer->cur(0);
        if (!cur) return std::nullopt;
        last_lig_id = cur->lig_id();
        last_num_comps = cur->lig_num_comps_in_ligation();
        comps_so_far = uint8_t(comps_so_far + last_num_comps);

        // Skip the base glyph.
        ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    }

    if (!is_mark_ligature && last_lig_id != 0) {
        // Re-adjust components for any marks following.
        const size_t idx = ctx.buffer->idx();
        size_t walked = 0;
        auto& slice = ctx.buffer->glyph_infos_mut();
        for (size_t i = idx; i < slice.size(); ++i) {
            GlyphInfo& glyph_info = slice[i];
            if (last_lig_id != glyph_info.lig_id()) break;
            walked += 1;

            const uint8_t this_comp = glyph_info.lig_comp();
            if (this_comp == 0) break;

            // Avoid the potential for a wrap-around bug when subtracting from
            // an unsigned integer,
            // c.f. https://github.com/harfbuzz/rustybuzz/issues/142
            const uint8_t new_lig_comp =
                uint8_t(comps_so_far - last_num_comps +
                        std::min<uint8_t>(this_comp, last_num_comps));
            glyph_info.set_lig_props_for_mark(lig_id, new_lig_comp);
        }
        // The marks are rewritten again by the next ligation, so a run of
        // ligatures over the same marks is quadratic; charge the walk once.
        ctx.buffer->charge_ops(walked);
    }

    return true;
}

} // namespace harfrust::ot
