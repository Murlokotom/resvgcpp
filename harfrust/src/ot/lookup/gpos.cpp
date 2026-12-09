// Port of harfrust-0.16.1/src/ot/lookup/gpos.rs: the GPOS subtable appliers.
//
// Positioning writes into `GlyphPosition` rather than rewriting the glyph run:
// value records adjust advances and offsets, cursive and mark lookups record an
// attachment chain (folded into final offsets later by `position_finish_offsets`).


#include <cstdio>
#include <cstdlib>

#include "ot/lookup/lookup.hpp"
#include "saturating.hpp"

namespace harfrust::ot {

bool apply_value(ApplyContext& ctx, size_t idx, const ValueRecord& record) {
    if (idx >= ctx.buffer->glyph_positions().size()) return false;
    if (record.offset + record.byte_len() > record.data.size()) return false;

    const bool horizontal = is_horizontal(ctx.buffer->direction());

    // Most kerning adjusts only the advance.
    if (record.format == value_format::X_ADVANCE) {
        if (record.byte_len() != 2) return false;
        const int16_t value = int16_t((uint16_t(record.data[record.offset]) << 8) |
                                      uint16_t(record.data[record.offset + 1]));
        if (!horizontal) return false;
        const int32_t x_advance = ctx.scale.scale_x(int32_t(value));
        GlyphPosition& pos = ctx.buffer->glyph_positions_mut()[idx];
        pos.x_advance = saturating_add_i32(pos.x_advance, x_advance);
        return value != 0;
    }

    // Port of `apply_value_fields`. Fields appear in the format's bit order.
    GlyphPosition& pos = ctx.buffer->glyph_positions_mut()[idx];
    size_t at = record.offset;
    bool worked = false;

    auto next = [&]() -> int16_t {
        if (at + 2 > record.data.size()) {
            at += 2;
            return 0;
        }
        const int16_t v = int16_t((uint16_t(record.data[at]) << 8) |
                                  uint16_t(record.data[at + 1]));
        at += 2;
        return v;
    };

    if ((record.format & value_format::X_PLACEMENT) != 0) {
        const int16_t value = next();
        worked |= value != 0;
        pos.x_offset = saturating_add_i32(pos.x_offset, ctx.scale.scale_x(int32_t(value)));
    }
    if ((record.format & value_format::Y_PLACEMENT) != 0) {
        const int16_t value = next();
        worked |= value != 0;
        pos.y_offset = saturating_add_i32(pos.y_offset, ctx.scale.scale_y(int32_t(value)));
    }
    if ((record.format & value_format::X_ADVANCE) != 0) {
        const int16_t value = next();
        if (value != 0 && ctx.buffer->glyph_infos()[idx].glyph_id == 1360) {
            std::fprintf(stderr, "XADV idx=%zu val=%d bufidx=%zu\n", idx, int(value),
                         ctx.buffer->idx());
        }
        worked |= horizontal && value != 0;
        if (horizontal) {
            pos.x_advance =
                saturating_add_i32(pos.x_advance, ctx.scale.scale_x(int32_t(value)));
        }
    }
    if ((record.format & value_format::Y_ADVANCE) != 0) {
        const int16_t value = next();
        worked |= !horizontal && value != 0;
        if (!horizontal) {
            pos.y_advance =
                saturating_sub_i32(pos.y_advance, ctx.scale.scale_y(int32_t(value)));
        }
    }
    // Device/variation fields follow. No variation store exists for the fonts
    // this port shapes, and upstream returns early without one, so they are
    // read (to keep the cursor honest) and ignored.
    if ((record.format & value_format::X_PLACEMENT_DEVICE) != 0) next();
    if ((record.format & value_format::Y_PLACEMENT_DEVICE) != 0) next();
    if ((record.format & value_format::X_ADVANCE_DEVICE) != 0) next();
    if ((record.format & value_format::Y_ADVANCE_DEVICE) != 0) next();

    return worked;
}

/// Finds the glyph after the current one, for the pair lookups.
///
/// Port of `SecondGlyph::search` / `get` / `resolve`: one search per lookup,
/// shared by all its pair subtables, and a "missing" result records how far the
/// search went so the caller can mark the buffer unsafe to concatenate.

void search_second_glyph(ApplyContext& ctx, SecondGlyph& second) {
    if (second.state != SecondGlyph::State::Unknown) return;

    SkippingIterator iter(ctx, false, MatchFn{});
    if (!iter.reset(iter.buffer.idx()).has_value()) iter.buffer.index_failed();
    size_t unsafe_to = 0;
    if (!iter.next(&unsafe_to)) {
        second.state = SecondGlyph::State::Missing;
        second.unsafe_to = unsafe_to;
        return;
    }
    const size_t index = iter.index();
    const auto& infos = iter.buffer.glyph_infos();
    if (index >= infos.size()) {
        second.state = SecondGlyph::State::Failed;
        return;
    }
    second.state = SecondGlyph::State::Found;
    second.index = index;
    // Port of `Self::Found { buf_idx: iter.buf_idx, .. }`: the iterator's own
    // cursor after a successful `next`, which is the index of the matched glyph
    // — *not* one past it. `apply_pair` leaves the cursor there when the pair
    // has no second value record, so the second glyph is considered as the
    // first glyph of the next pair. Advancing past it here drops every other
    // kerning pair in a run ("AVATAR" loses the second V-A and the A-T).
    second.buf_idx = index;
    second.glyph = infos[index].glyph_id;
}

/// Port of `SecondGlyph::resolve`: the found tuple, or nullopt after marking
/// the buffer unsafe to concatenate.

std::optional<std::tuple<size_t, size_t, uint32_t>> resolve_second_glyph(
    ApplyContext& ctx, SecondGlyph& second) {
    switch (second.state) {
        case SecondGlyph::State::Found:
            return std::make_tuple(second.index, second.buf_idx, second.glyph);
        case SecondGlyph::State::Missing:
            ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second.unsafe_to);
            return std::nullopt;
        case SecondGlyph::State::Unknown:
        case SecondGlyph::State::Failed:
            return std::nullopt;
    }
    return std::nullopt;
}

/// Port of `apply_pair`.

bool apply_pair(ApplyContext& ctx, size_t second_index, size_t buf_idx,
                const ValueRecord& value1, const ValueRecord& value2) {
    const bool has_value2 = value2.byte_len() != 0;
    const bool worked1 = value1.byte_len() != 0 &&
                         apply_value(ctx, ctx.buffer->idx(), value1);
    const bool worked2 = has_value2 && apply_value(ctx, second_index, value2);
    if (worked1 || worked2) {
        ctx.buffer->unsafe_to_break(ctx.buffer->idx(), second_index + 1);
    } else {
        // Even a zero-valued record is a hazard: a different second glyph could
        // select a non-zero one.
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
    }
    if (has_value2) {
        buf_idx += 1;
        // https://github.com/harfbuzz/harfbuzz/issues/3824
        // https://github.com/harfbuzz/harfbuzz/issues/3888#issuecomment-1326781116
        ctx.buffer->unsafe_to_break(ctx.buffer->idx(), buf_idx + 1);
    }
    ctx.buffer->set_idx(buf_idx);
    return true;
}

/// Reads a GPOS PairPos subtable at the start of `data`.

std::optional<Anchor> resolve_anchor(std::span<const uint8_t> data, size_t at) {
    const auto format = Uints::at(data, at, 1, 2);
    if (!format.has_value()) return std::nullopt;
    // Formats 1 and 2 both start with x and y; format 3 has device offsets
    // after them, which only matter for hinting.
    const auto x = Uints::at(data, at + 2, 1, 2);
    const auto y = Uints::at(data, at + 4, 1, 2);
    if (!x.has_value() || !y.has_value()) return std::nullopt;
    return Anchor{float(int16_t(x->get(0).value())), float(int16_t(y->get(0).value()))};
}

/// Reads a GPOS CursivePos subtable at the start of `data`.
///
/// Port of `CursivePos::read` (format 1): format, coverage offset, entry/exit
/// count, then two anchor offsets per covered glyph.

void reverse_cursive_minor_offset(Buffer& buffer, size_t start, Direction direction,
                                  size_t new_parent) {
    struct Link {
        size_t i;
        size_t j;
        int16_t chain;
        uint8_t attach_kind;
    };
    std::vector<Link> links;
    size_t i = start;
    auto& pos = buffer.glyph_positions_mut();

    // HarfBuzz recurses along the chain and stops MAX_NESTING_LEVEL links deep;
    // the links are listed here instead of held on the call stack.
    for (size_t step = 0; step <= MAX_NESTING_LEVEL; ++step) {
        if (i >= pos.size()) break;
        const int16_t chain = pos[i].get_attach_chain();
        const uint8_t kind = pos[i].get_attach_type();
        if (chain == 0 || (kind & attach_type::CURSIVE) == 0) break;
        // Clearing each link on the way also ends a looping chain.
        pos[i].set_attach_chain(0);
        const int64_t j_signed = int64_t(i) + int64_t(chain);
        if (j_signed < 0 || size_t(j_signed) >= pos.size() || size_t(j_signed) == new_parent) {
            break;
        }
        const size_t j = size_t(j_signed);
        links.push_back(Link{i, j, chain, kind});
        i = j;
    }

    // Turn the links around from the far end, so each glyph is read before the
    // link that leads to it rewrites it.
    for (auto it = links.rbegin(); it != links.rend(); ++it) {
        const int32_t offset = is_horizontal(direction) ? pos[it->i].y_offset
                                                        : pos[it->i].x_offset;
        const int32_t negated = saturating_neg_i32(offset);
        if (is_horizontal(direction)) {
            pos[it->j].y_offset = negated;
        } else {
            pos[it->j].x_offset = negated;
        }
        pos[it->j].set_attach_chain(int16_t(-it->chain));
        pos[it->j].set_attach_type(it->attach_kind);
    }
}

/// Port of `Marks::get`: the anchor and class of mark `index`.

std::optional<std::pair<Anchor, size_t>> marks_get(const Marks& marks, size_t index) {
    if (index >= marks.count) return std::nullopt;
    const size_t pos = 2 + index * 4;  // count(2) + class(2) + offset(2)
    const auto cls = Uints::at(marks.data, pos, 1, 2);
    const auto off = Uints::at(marks.data, pos + 2, 1, 2);
    if (!cls.has_value() || !off.has_value()) return std::nullopt;
    const size_t at = off->get(0).value();
    if (at >= marks.data.size()) return std::nullopt;
    const auto a = resolve_anchor(marks.data, at);
    if (!a.has_value()) return std::nullopt;
    return std::make_pair(*a, size_t(cls->get(0).value()));
}

/// Port of `AnchorRows::read`: rows after a count, `columns` offsets each.

AnchorRows anchor_rows_read(std::span<const uint8_t> data, size_t count_width,
                            uint16_t columns, size_t width) {
    AnchorRows rows;
    const auto count = Uints::at(data, 0, 1, count_width);
    if (!count.has_value()) return rows;
    rows.data = data;
    rows.rows = count->get(0).value();
    rows.columns = columns;
    rows.offsets_at = count_width;
    (void)width;
    return rows;
}

/// Port of `AnchorRows::get`: the anchor in `row` for mark class `column`.

std::optional<Anchor> anchor_rows_get(const AnchorRows& rows, size_t row, size_t column) {
    if (row >= rows.rows || column >= rows.columns) return std::nullopt;
    const size_t index = row * rows.columns + column;
    const auto off = Uints::at(rows.data, rows.offsets_at + index * 2, 1, 2);
    if (!off.has_value()) return std::nullopt;
    const size_t at = off->get(0).value();
    if (at == 0 || at >= rows.data.size()) return std::nullopt;
    return resolve_anchor(rows.data, at);
}

/// Reads a GPOS MarkBasePos subtable at the start of `data`.
///
/// Port of `MarkBasePosFormat1`: format, mark coverage, base coverage,
/// mark class count, mark array offset, base array offset.

bool CachedSubtable::apply_single_pos1(ApplyContext& ctx) const {
    const SinglePos1& single_pos1 = payload_as<SinglePos1>();
    apply_value(ctx, ctx.buffer->idx(), single_pos1.value);
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}


bool CachedSubtable::apply_single_pos2(ApplyContext& ctx, uint32_t index) const {
    const SinglePos2& single_pos2 = payload_as<SinglePos2>();
    // A glyph covered past the end of the values has none.
    if (index >= single_pos2.count) return false;
    ValueRecord value = single_pos2.values;
    value.offset += value.byte_len() * index;
    apply_value(ctx, ctx.buffer->idx(), value);
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}


bool CachedSubtable::apply_pair_pos1(ApplyContext& ctx, uint32_t index,
                                     SecondGlyph& second) const {
    const PairPos1& pair_pos1 = payload_as<PairPos1>();
    if (index >= pair_pos1.pair_sets.size()) return false;

    search_second_glyph(ctx, second);
    const auto resolved = resolve_second_glyph(ctx, second);
    if (!resolved.has_value()) return false;
    const auto [second_index, buf_idx, second_glyph] = *resolved;

    const std::vector<PairValue>& set = pair_pos1.pair_sets[index];
    // Binary search by second glyph, as the pair set is sorted.
    size_t lo = 0;
    size_t hi = set.size();
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (set[mid].second < second_glyph) {
            lo = mid + 1;
        } else if (set[mid].second > second_glyph) {
            hi = mid;
        } else {
            const PairValue& pair = set[mid];
            return apply_pair(ctx, second_index, buf_idx, pair.value1, pair.value2);
        }
    }
    // The same hazard the digest reports, found the long way.
    ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
    return false;
}


bool CachedSubtable::apply_cursive_pos(ApplyContext& ctx, uint32_t index) const {
    const CursivePos& cursive_pos = payload_as<CursivePos>();
    if (size_t(index) >= cursive_pos.anchors.size()) return false;
    const CursivePos::EntryExit& this_record = cursive_pos.anchors[index];
    if (!this_record.entry.has_value()) return false;

    // Find the preceding glyph that the entry anchor attaches to.
    SkippingIterator iter(ctx, false, MatchFn{});
    iter.reset_fast(iter.buffer.idx());
    size_t unsafe_from = 0;
    if (!iter.prev(&unsafe_from)) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(unsafe_from, ctx.buffer->idx() + 1);
        return false;
    }
    const size_t i = iter.index();
    const auto& infos = iter.buffer.glyph_infos();
    if (i >= infos.size()) return false;
    const uint32_t prev = infos[i].glyph_id;
    const auto index_prev = coverage.get(prev);
    if (!index_prev.has_value()) return false;
    if (size_t(*index_prev) >= cursive_pos.anchors.size()) return false;
    const auto& exit_prev = cursive_pos.anchors[*index_prev].exit;
    if (!exit_prev.has_value()) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(i, iter.buffer.idx() + 1);
        return false;
    }

    const Anchor& exit = *exit_prev;
    const Anchor& entry = *this_record.entry;

    const float exit_x = ctx.scale.scale_x_unrounded(exit.x);
    const float exit_y = ctx.scale.scale_y_unrounded(exit.y);
    const float entry_x = ctx.scale.scale_x_unrounded(entry.x);
    const float entry_y = ctx.scale.scale_y_unrounded(entry.y);

    // Round the difference, rather than subtracting rounded anchors.
    int32_t x_offset = Scale::round_(entry_x - exit_x);
    int32_t y_offset = Scale::round_(entry_y - exit_y);
    const int32_t exit_x_r = Scale::round_(exit_x);
    const int32_t exit_y_r = Scale::round_(exit_y);
    const int32_t entry_x_r = Scale::round_(entry_x);
    const int32_t entry_y_r = Scale::round_(entry_y);

    const Direction direction = ctx.buffer->direction();
    const size_t j = ctx.buffer->idx();
    ctx.buffer->unsafe_to_break(i, j + 1);

    auto& pos = ctx.buffer->glyph_positions_mut();
    if (j >= pos.size() || i >= pos.size()) return false;
    GlyphPosition prev_pos = pos[i];
    GlyphPosition this_pos = pos[j];
    switch (direction) {
        case Direction::LeftToRight:
            prev_pos.x_advance = saturating_add_i32(exit_x_r, prev_pos.x_offset);
            {
                const int32_t d = saturating_add_i32(entry_x_r, this_pos.x_offset);
                this_pos.x_advance = saturating_sub_i32(this_pos.x_advance, d);
                this_pos.x_offset = saturating_sub_i32(this_pos.x_offset, d);
            }
            break;
        case Direction::RightToLeft:
            {
                const int32_t d = saturating_add_i32(exit_x_r, prev_pos.x_offset);
                prev_pos.x_advance = saturating_sub_i32(prev_pos.x_advance, d);
                prev_pos.x_offset = saturating_sub_i32(prev_pos.x_offset, d);
                this_pos.x_advance = saturating_add_i32(entry_x_r, this_pos.x_offset);
            }
            break;
        case Direction::TopToBottom:
            prev_pos.y_advance = saturating_add_i32(exit_y_r, prev_pos.y_offset);
            {
                const int32_t d = saturating_add_i32(entry_y_r, this_pos.y_offset);
                this_pos.y_advance = saturating_sub_i32(this_pos.y_advance, d);
                this_pos.y_offset = saturating_sub_i32(this_pos.y_offset, d);
            }
            break;
        case Direction::BottomToTop:
            {
                const int32_t d = saturating_add_i32(exit_y_r, prev_pos.y_offset);
                prev_pos.y_advance = saturating_sub_i32(prev_pos.y_advance, d);
                prev_pos.y_offset = saturating_sub_i32(prev_pos.y_offset, d);
                this_pos.y_advance = entry_y_r;
            }
            break;
        case Direction::Invalid:
            break;
    }
    pos[i] = prev_pos;
    pos[j] = this_pos;

    // Attach the child to its parent in the cross direction. The parent stays
    // on the baseline; right to left, the common Arabic case, the later glyph
    // is the parent.
    size_t child = i;
    size_t parent = j;
    // The low 16 bits of the props are the lookup flags.
    if ((uint16_t(ctx.lookup_props) & lookup_flags::RIGHT_TO_LEFT) == 0) {
        std::swap(child, parent);
        x_offset = saturating_neg_i32(x_offset);
        y_offset = saturating_neg_i32(y_offset);
    }

    // If the child was attached elsewhere, reverse that chain so it now hangs
    // off the new parent.
    reverse_cursive_minor_offset(*ctx.buffer, child, direction, parent);

    {
        auto& positions = ctx.buffer->glyph_positions_mut();
        GlyphPosition& child_pos = positions[child];
        child_pos.set_attach_type(attach_type::CURSIVE);
        const int64_t chain = int64_t(parent) - int64_t(child);
        child_pos.set_attach_chain(int16_t(chain));
        // A distance that doesn't fit the chain field leaves the glyph
        // unattached, as in HarfBuzz. So does -32768, whose reverse doesn't
        // fit: the chain is negated below and again when it is reversed.
        if (int64_t(child_pos.get_attach_chain()) != chain || chain == int64_t(INT16_MIN)) {
            child_pos.set_attach_chain(0);
        }
        if (is_horizontal(direction)) {
            child_pos.y_offset = y_offset;
        } else {
            child_pos.x_offset = x_offset;
        }
        const int16_t child_chain = child_pos.get_attach_chain();
        ctx.buffer->or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);

        // If the parent was attached to the child, separate them.
        // https://github.com/harfbuzz/harfbuzz/issues/2469
        GlyphPosition& parent_pos = positions[parent];
        if (parent_pos.get_attach_chain() == -child_chain) {
            parent_pos.set_attach_chain(0);
            if (is_horizontal(direction)) {
                parent_pos.y_offset = 0;
            } else {
                parent_pos.x_offset = 0;
            }
        }
    }
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}

/// Port of `accept_base`: whether the glyph at `idx` may be a mark's base.

bool accept_base(const Buffer& buffer, size_t idx) {
    const auto& infos = buffer.glyph_infos();
    if (idx >= infos.size()) return false;
    const GlyphInfo& info = infos[idx];
    if (!info.multiplied() || info.lig_comp() == 0 || idx == 0) return true;
    const GlyphInfo& prev = infos[idx - 1];
    return prev.is_mark() || !prev.multiplied() || info.lig_id() != prev.lig_id() ||
           info.lig_comp() != uint8_t(prev.lig_comp() + 1);
}

/// Port of `accept_ligature`.

bool accept_ligature(const Buffer& buffer, size_t idx) {
    const auto& infos = buffer.glyph_infos();
    if (idx >= infos.size()) return false;
    const GlyphInfo& info = infos[idx];
    return !info.multiplied() || info.lig_comp() == 0;
}

/// Port of `cross_offset`: the cross-direction offset of the glyph at `index`,
/// summed along its attachment chain.

std::optional<int32_t> cross_offset(const Buffer& buffer, size_t start, bool reversed) {
    const auto& pos = buffer.glyph_positions();
    const Direction direction = buffer.direction();
    if (start >= pos.size() || start >= buffer.len()) return std::nullopt;
    const auto cross = [direction](const GlyphPosition& p) {
        return is_horizontal(direction) ? p.y_offset : p.x_offset;
    };
    size_t index = start;
    int32_t offset = cross(pos[index]);
    // An acyclic chain has at most len - 1 links. Cursive lookups with
    // different flags can form a cycle, so bound the walk by the glyph count,
    // as HarfBuzz does.
    for (size_t step = 1; step < buffer.len(); ++step) {
        const GlyphPosition& this_pos = pos[index];
        if ((this_pos.get_attach_type() & attach_type::CURSIVE) == 0 ||
            this_pos.get_attach_chain() == 0) {
            break;
        }
        const int64_t chain = this_pos.get_attach_chain();
        const int64_t next = int64_t(index) + (reversed ? -chain : chain);
        if (next < 0 || size_t(next) >= pos.size()) break;
        index = size_t(next);
        offset = saturating_add_i32(offset, cross(pos[index]));
    }
    return offset;
}

/// Port of `attach_mark`: records that the current glyph is a mark attached to
/// `base_pos`, with the two anchors' relative offset.

bool attach_mark(ApplyContext& ctx, const Anchor& base_anchor, const Anchor& mark_anchor,
                 size_t base_pos) {
    const int32_t x_offset = ctx.scale_x(base_anchor.x - mark_anchor.x);
    const int32_t y_offset = ctx.scale_y(base_anchor.y - mark_anchor.y);
    // Resolve the base first so a bad index leaves the buffer untouched.
    const auto base_offset = cross_offset(*ctx.buffer, base_pos, false);
    if (!base_offset.has_value()) return false;

    ctx.buffer->unsafe_to_break(base_pos, ctx.buffer->idx() + 1);
    const bool horizontal = is_horizontal(ctx.buffer->direction());
    const size_t idx = ctx.buffer->idx();

    auto& positions = ctx.buffer->glyph_positions_mut();
    if (idx >= positions.size()) return false;
    GlyphPosition& pos = positions[idx];

    // A distance that doesn't fit the chain field leaves the mark unattached,
    // as in HarfBuzz.
    const int64_t chain = int64_t(base_pos) - int64_t(idx);
    if (chain < INT16_MIN || chain > INT16_MAX) {
        pos.set_attach_chain(0);
        ctx.buffer->set_idx(ctx.buffer->idx() + 1);
        return true;
    }

    pos.x_offset = x_offset;
    pos.y_offset = y_offset;
    if (horizontal) {
        pos.y_offset = saturating_add_i32(pos.y_offset, *base_offset);
    } else {
        pos.x_offset = saturating_add_i32(pos.x_offset, *base_offset);
    }
    pos.set_attach_type(attach_type::MARK);
    pos.set_attach_chain(int16_t(chain));
    ctx.buffer->or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);
    ctx.buffer->set_idx(ctx.buffer->idx() + 1);
    return true;
}

/// Port of `find_mark_base`: searches back from the current glyph for the base
/// a mark attaches to, remembering the result for the marks that follow.

std::optional<size_t> find_mark_base(ApplyContext& ctx, bool (*accept)(const Buffer&, size_t),
                                     const Coverage& coverage) {
    if (ctx.last_base_until > ctx.buffer->idx()) {
        ctx.last_base_until = 0;
        ctx.last_base = -1;
    }
    const size_t last_base_until = ctx.last_base_until;
    int32_t last_base = ctx.last_base;

    // Search without `SkippingIterator::prev()` to avoid O(n^2) behaviour.
    SkippingIterator iter(ctx, false, MatchFn{});
    iter.set_lookup_props(uint32_t(lookup_flags::IGNORE_MARKS));
    size_t j = iter.buffer.idx();
    while (j > last_base_until) {
        MatchResult matched = iter.match_at(j - 1, 0);
        // https://github.com/harfbuzz/harfbuzz/issues/4124
        if (matched == MatchResult::Match && !accept(iter.buffer, j - 1)) {
            const auto& infos = iter.buffer.glyph_infos();
            const bool in_coverage =
                j - 1 < infos.size() && coverage.covers(infos[j - 1].glyph_id);
            if (!in_coverage) matched = MatchResult::Skip;
        }
        if (matched != MatchResult::Skip) {
            last_base = matched == MatchResult::Match ? int32_t(j) - 1 : -1;
            break;
        }
        j -= 1;
    }

    // The memo only amortizes the search while the buffer index moves forward.
    // A contextual lookup recursing here out of order drops it and the search
    // starts over; charge the glyphs searched so a font cannot repeat that
    // without bound.
    if (!ctx.buffer->charge_ops(iter.buffer.idx() - j)) return std::nullopt;

    ctx.last_base_until = uint32_t(iter.buffer.idx());
    ctx.last_base = last_base;
    if (last_base == -1) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(0, iter.buffer.idx() + 1);
        return std::nullopt;
    }
    return size_t(last_base);
}


bool CachedSubtable::apply_mark_base_pos(ApplyContext& ctx, uint32_t index) const {
    const MarkBasePos& mark_base = payload_as<MarkBasePos>();
    const size_t mark_index = index;
    const auto base_pos = find_mark_base(ctx, accept_base, mark_base.base_coverage);
    if (!base_pos.has_value()) return false;

    const auto& infos = ctx.buffer->glyph_infos();
    if (*base_pos >= infos.size()) return false;
    const uint32_t base = infos[*base_pos].glyph_id;
    const auto base_index = mark_base.base_coverage.get(base);
    if (!base_index.has_value()) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(*base_pos, ctx.buffer->idx() + 1);
        return false;
    }
    const auto mark = marks_get(mark_base.marks, mark_index);
    if (!mark.has_value()) return false;
    const auto base_anchor =
        anchor_rows_get(mark_base.bases, *base_index, mark->second);
    if (!base_anchor.has_value()) return false;
    return attach_mark(ctx, *base_anchor, mark->first, *base_pos);
}


bool CachedSubtable::apply_mark_lig_pos(ApplyContext& ctx, uint32_t index) const {
    const MarkLigPos& mark_lig = payload_as<MarkLigPos>();
    const size_t mark_index = index;
    const auto lig_pos = find_mark_base(ctx, accept_ligature, mark_lig.ligature_coverage);
    if (!lig_pos.has_value()) return false;

    const auto& infos = ctx.buffer->glyph_infos();
    if (*lig_pos >= infos.size()) return false;
    const GlyphInfo lig_info = infos[*lig_pos];
    const uint8_t lig_id = lig_info.lig_id();
    const auto lig_index = mark_lig.ligature_coverage.get(lig_info.glyph_id);
    if (!lig_index.has_value()) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(*lig_pos, ctx.buffer->idx() + 1);
        return false;
    }

    // The ligature array's offset for this ligature, then its component rows.
    const auto lig_offset =
        Uints::at(mark_lig.ligature_data, mark_lig.ligature_offsets_at + *lig_index * 2, 1, 2);
    if (!lig_offset.has_value()) return false;
    const size_t at = lig_offset->get(0).value();
    if (at == 0 || at >= mark_lig.ligature_data.size()) return false;

    AnchorRows components = anchor_rows_read(mark_lig.ligature_data.subspan(at), 2,
                                             mark_lig.mark_class_count, 2);
    const uint32_t comp_count = components.rows;
    if (comp_count == 0) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(*lig_pos, ctx.buffer->idx() + 1);
        return false;
    }

    // A mark from the same ligature attaches to its own component; otherwise
    // to the last one.
    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return false;
    const uint8_t mark_id = cur->lig_id();
    const uint32_t mark_comp = cur->lig_comp();
    const uint32_t comp_index =
        (lig_id != 0 && lig_id == mark_id && mark_comp > 0)
            ? (std::min(mark_comp, comp_count) - 1)
            : (comp_count - 1);

    const auto mark = marks_get(mark_lig.marks, mark_index);
    if (!mark.has_value()) return false;
    const auto base_anchor = anchor_rows_get(components, comp_index, mark->second);
    if (!base_anchor.has_value()) return false;
    return attach_mark(ctx, *base_anchor, mark->first, *lig_pos);
}


bool CachedSubtable::apply_mark_mark_pos(ApplyContext& ctx, uint32_t index) const {
    const MarkMarkPos& mark_mark = payload_as<MarkMarkPos>();
    const size_t mark1_index = index;
    // Search back for a mark, stopping at the first glyph that isn't one.
    const uint32_t saved_props = ctx.lookup_props;
    SkippingIterator iter(ctx, false, MatchFn{});
    iter.reset_fast(iter.buffer.idx());
    iter.set_lookup_props(saved_props & ~uint32_t(lookup_flags::IGNORE_FLAGS));
    size_t unsafe_from = 0;
    if (!iter.prev(&unsafe_from)) {
        iter.buffer.unsafe_to_concat_from_outbuffer(unsafe_from, iter.buffer.idx() + 1);
        return false;
    }
    const size_t mark2_pos = iter.index();
    const auto& infos = ctx.buffer->glyph_infos();
    if (mark2_pos >= infos.size()) return false;
    const GlyphInfo mark2 = infos[mark2_pos];
    if (!mark2.is_mark()) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(mark2_pos, ctx.buffer->idx() + 1);
        return false;
    }
    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return false;
    const uint8_t id1 = cur->lig_id();
    const uint8_t comp1 = cur->lig_comp();
    const uint8_t id2 = mark2.lig_id();
    const uint8_t comp2 = mark2.lig_comp();
    const bool matches = (id1 == id2)
                             // Marks of the same base, or of the same ligature
                             // component.
                             ? (id1 == 0 || comp1 == comp2)
                             // One of the marks may itself be a ligature.
                             : ((id1 > 0 && comp1 == 0) || (id2 > 0 && comp2 == 0));
    if (!matches) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(mark2_pos, ctx.buffer->idx() + 1);
        return false;
    }
    const auto mark2_index = mark_mark.mark2_coverage.get(mark2.glyph_id);
    if (!mark2_index.has_value()) return false;
    const auto mark = marks_get(mark_mark.marks1, mark1_index);
    if (!mark.has_value()) return false;
    const auto mark2_anchor = anchor_rows_get(mark_mark.marks2, *mark2_index, mark->second);
    if (!mark2_anchor.has_value()) return false;
    return attach_mark(ctx, *mark2_anchor, mark->first, mark2_pos);
}

/// Port of `ParsedRule::apply`: match the input, then the lookahead and the
/// backtrack for a chained rule, and apply the lookup records.

bool CachedSubtable::apply_pair_pos2(ApplyContext& ctx, SecondGlyph& second) const {
    const PairPos2& pair_pos2 = payload_as<PairPos2>();
    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return false;
    const uint32_t first = cur->glyph_id;

    search_second_glyph(ctx, second);
    const auto resolved = resolve_second_glyph(ctx, second);
    if (!resolved.has_value()) return false;
    const auto [second_index, buf_idx, second_glyph] = *resolved;

    const uint32_t class1 = pair_pos2.class_def1.get(first);
    const uint32_t class2 = pair_pos2.class_def2.get(second_glyph);
    // Classes past 16 bits are outside any matrix.
    if (((class1 | class2) >> 16) != 0) {
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
        return false;
    }
    if (class1 >= pair_pos2.class1_count || class2 >= pair_pos2.class2_count) {
        return false;
    }

    const size_t len1 = ValueRecord{{}, 0, pair_pos2.format1}.byte_len();
    const size_t len2 = ValueRecord{{}, 0, pair_pos2.format2}.byte_len();
    const size_t record_len = len1 + len2;
    const size_t at = (size_t(class1) * pair_pos2.class2_count + class2) * record_len;
    if (at + record_len > pair_pos2.matrix.size()) {
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), second_index + 1);
        return false;
    }

    const ValueRecord value1{pair_pos2.matrix, at, pair_pos2.format1};
    const ValueRecord value2{pair_pos2.matrix, at + len1, pair_pos2.format2};
    return apply_pair(ctx, second_index, buf_idx, value1, value2);
}


} // namespace harfrust::ot
