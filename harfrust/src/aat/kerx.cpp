// Port of harfrust-0.16.1/src/aat/kerx.rs
//
// `kerx` is Apple's extended kerning table and the only positioning table with
// five real formats:
//
//   format 0  a sorted pair list (identical in shape to `kern` format 0),
//   format 1  an extended state machine with a *circular* kerning history,
//   format 2  two class lookups indexing a value array,
//   format 4  an extended state machine doing mark/cursive attachment,
//   format 6  row/column lookups indexing a value matrix, optionally with a
//             tuple vector.
//
// Differences from `kern` that are easy to get wrong:
//  * format 1 does **not** pop the stack. CoreText keeps an eight-slot circular
//    history and walks it from the current position for every action, so the
//    same pushed glyph can be kerned by several actions. A destructive pop is
//    the natural reading of the spec and gives different output.
//  * format 1 terminates on `-1` without popping a glyph; `kern`'s format 1
//    terminates on an odd value and does pop.
//  * format 1's action index advances by `tuple_count`, and the value it reads
//    is the first of the tuple; the rest are for variation, which upstream
//    ignores.
//  * format 4's control-point coordinates are scaled *before* subtracting, and
//    its action index is scaled by 2 (anchor points) or 4 (coordinates).
//  * `process_direction` (coverage bit 28) decides whether the machine runs on a
//    reversed copy of the buffer, which is separate from the text direction.

#include "aat/kerx.hpp"

#include <algorithm>
#include <optional>
#include <vector>

#include "aat/common.hpp"
#include "aat/kern.hpp"
#include "aat/layout.hpp"
#include "buffer.hpp"
#include "ot/apply.hpp"
#include "ot/gpos/mod.hpp"
#include "saturating.hpp"
#include "scale.hpp"
#include "tables/ankr.hpp"
#include "tables/kerx.hpp"

namespace harfrust::aat {

namespace {

using read_fonts::tables::aat::ExtendedStateTable;
using read_fonts::tables::aat::StateEntry;
using read_fonts::tables::kerx::Subtable;
using read_fonts::tables::kerx::Subtable1;
using read_fonts::tables::kerx::Subtable2;
using read_fonts::tables::kerx::Subtable4;
using read_fonts::tables::kerx::Subtable4Actions;
using read_fonts::tables::kerx::Subtable6;

/// Port of `KerxStateEntryExt::is_action_initiable` / `has_push` / `has_mark`:
/// bit 15.
bool has_push(const StateEntry& entry) { return (entry.flags & 0x8000) != 0; }
/// Port of `is_actionable`: an action index that is not the `0xFFFF` sentinel.
bool is_actionable(const StateEntry& entry) { return entry.payload_mark != 0xFFFF; }
/// Port of `action_index`.
uint16_t action_index(const StateEntry& entry) { return entry.payload_mark; }
/// Port of `has_advance`: bit 14 clear.
bool has_advance(const StateEntry& entry) { return (entry.flags & 0x4000) == 0; }

/// Port of the `EntryPredicate` wrappers the accelerators take.
bool kerx_is_actionable(const StateEntry& e) { return is_actionable(e); }
bool kerx_can_advance(const StateEntry& e) { return has_advance(e); }

/// Port of `collect_initial_glyphs`: the glyphs whose class acts from the start
/// state.
void collect_initial_glyphs(const ExtendedStateTable& machine,
                            const read_fonts::FontData& data, U32Set& glyphs,
                            uint32_t /*num_glyphs*/) {
    U32Set classes;
    const size_t reachable = extended_class_count(machine.n_classes(), data);
    for (size_t i = 0; i < reachable; ++i) {
        const auto entry = machine.entry(START_OF_TEXT, uint16_t(i));
        if (!entry.has_value()) continue;
        if (entry->new_state == START_OF_TEXT && !has_push(*entry) && !is_actionable(*entry)) {
            continue;
        }
        classes.insert(uint32_t(i));
    }

    // And the glyphs in those classes: walk the lookup's covered range.
    const auto filter = [&classes](uint32_t klass) { return classes.contains(klass); };
    if (filter(uint32_t(layout::class_::DELETED_CLASS))) glyphs.insert(layout::DELETED_GLYPH);
    { U32SetCollector sink(glyphs); machine.class_table().collect_glyphs(sink, filter); }
}

/// Port of `collect_second_glyphs`: the glyph classes that can *complete* an
/// action, or `nullopt` when the machine's end-of-text/out-of-bounds column can
/// act (in which case no glyph set can gate it).
std::optional<U32Set> collect_second_glyphs(const ExtendedStateTable& machine,
                                            uint32_t /*num_glyphs*/) {
    // HarfBuzz's one-page class filter: outside 4..=512 columns, give up.
    if (machine.n_classes() < 4 || machine.n_classes() > 512) return std::nullopt;

    U32Set classes;
    U32Set visited;
    std::vector<int32_t> queue;
    visited.insert(uint32_t(START_OF_TEXT));
    queue.push_back(START_OF_TEXT);
    while (!queue.empty()) {
        const int32_t state = queue.back();
        queue.pop_back();
        for (size_t cls = 0; cls < machine.n_classes(); ++cls) {
            const auto entry = machine.entry(state, uint16_t(cls));
            if (!entry.has_value()) return std::nullopt;
            if (is_actionable(*entry)) {
                if (cls == size_t(layout::class_::END_OF_TEXT) ||
                    cls == size_t(layout::class_::OUT_OF_BOUNDS)) {
                    return std::nullopt;
                }
                classes.insert(uint32_t(cls));
            }
            if (visited.insert(uint32_t(entry->new_state))) {
                queue.push_back(entry->new_state);
            }
        }
    }

    U32Set glyphs;
    const auto filter = [&classes](uint32_t klass) { return classes.contains(klass); };
    if (filter(uint32_t(layout::class_::DELETED_CLASS))) glyphs.insert(layout::DELETED_GLYPH);
    { U32SetCollector sink(glyphs); machine.class_table().collect_glyphs(sink, filter); }
    return glyphs;
}

/// Port of `resolve_tuple_kerning` for the pair formats: with a tuple count the
/// pair value is an offset to the first tuple value.
int32_t resolve_tuple_kerning(int32_t value, uint32_t tuple_count,
                              const read_fonts::FontData& data) {
    if (tuple_count == 0) return value;
    if (value < 0) return 0;
    return int32_t(data.read_i16(size_t(value)).value_or(0));
}

/// Port of `apply_simple_kerning`: the shared pair walk for 0/2/6.
///
/// The only difference from `kern`'s version is the glyph-set gate and the tuple
/// resolution, both of which live in the kerning closure.
template <typename SimpleKerning>
void apply_simple_kerning(AatApplyContext& c, const Subtable& subtable, const SimpleKerning& kind) {
    const Scale scale = c.scale;
    const ot::LayoutData apply_layout{c.layout.ot, c.layout.units_per_em};
    ot::ApplyContext ctx(ot::LayoutTableKind::Gpos, apply_layout, c.scale, *c.buffer);
    ctx.set_lookup_mask(c.plan->kern_mask);
    ctx.lookup_props = ot::lookup_flags::IGNORE_MARKS;
    ctx.update_matchers();

    Buffer& buf = *ctx.buffer;
    const bool horizontal = is_horizontal(buf.direction());
    const bool cross_stream = subtable.is_cross_stream();
    const U32Set& first_set = *c.first_set;
    const U32Set& second_set = *c.second_set;

    // Absolute indices, as upstream's `info.get(i)` is: `cur()` offsets them by
    // the cursor, which a previous pass leaves at the run's end.
    size_t i = 0;
    ot::SkippingIterator iter(ctx, false, ot::MatchFn{});
    while (i < buf.len()) {
        const auto* infos = &buf.glyph_infos();
        const auto* info_i = i < infos->size() ? &(*infos)[i] : nullptr;
        if (info_i == nullptr || (info_i->mask & c.plan->kern_mask) == 0) {
            ++i;
            continue;
        }

        iter.reset_fast(i);
        size_t unsafe_to = 0;
        if (!iter.next(&unsafe_to)) {
            buf.unsafe_to_concat(i, unsafe_to);
            ++i;
            continue;
        }
        const size_t j = iter.index();

        const auto* current = &buf.glyph_infos();
        const auto* first = i < current->size() ? &(*current)[i] : nullptr;
        const auto* second = j < current->size() ? &(*current)[j] : nullptr;
        if (first == nullptr || second == nullptr) {
            i = j;
            continue;
        }
        int32_t kern = 0;
        if (!first_set.contains(first->glyph_id) || !second_set.contains(second->glyph_id)) {
            kern = 0;
        } else {
            const auto value = kind.simple_kerning(first->glyph_id, second->glyph_id);
            kern = !value.has_value()
                       ? 0
                       : (kind.resolves_tuples()
                              ? resolve_tuple_kerning(*value, subtable.tuple_count, kind.data())
                              : *value);
        }

        if (kern != 0) {
            auto& positions = buf.glyph_positions_mut();
            apply_pair_kerning(positions, i, j, kern, horizontal, cross_stream, scale);
            if (cross_stream) {
                buf.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);
            }
            buf.unsafe_to_break(i, j + 1);
        }
        i = j;
    }
}

/// The three pair formats, behind one interface so `apply_simple_kerning` is
/// written once.
struct SimpleFormat0 {
    const read_fonts::tables::kerx::Subtable0& inner;
    const read_fonts::FontData& bytes;

    std::optional<int32_t> simple_kerning(uint32_t left, uint32_t right) const {
        return inner.kerning(left, right);
    }
    /// Format 0 carries a tuple offset when the subtable has tuples.
    [[nodiscard]] bool resolves_tuples() const { return true; }
    [[nodiscard]] const read_fonts::FontData& data() const { return bytes; }
};

struct SimpleFormat2 {
    const Subtable2& inner;
    std::optional<int32_t> simple_kerning(uint32_t left, uint32_t right) const {
        return inner.kerning(left, right);
    }
    [[nodiscard]] bool resolves_tuples() const { return true; }
    [[nodiscard]] const read_fonts::FontData& data() const { return inner.data; }
};

struct SimpleFormat6 {
    const Subtable6& inner;
    std::optional<int32_t> simple_kerning(uint32_t left, uint32_t right) const {
        return inner.kerning(left, right);
    }
    /// Format 6 already applied its kerning vector, so the value is final.
    [[nodiscard]] bool resolves_tuples() const { return false; }
    [[nodiscard]] const read_fonts::FontData& data() const { return inner.data; }
};

/// Port of `StateTableDriver` for format 1.
struct Driver1 {
    std::array<size_t, 8> stack{};
    size_t depth = 0;
    size_t stack_pos = 0;

    /// Port of `Driver1::perform_action`.
    bool perform_action(const Subtable1& aat, const StateEntry& entry, bool has_cross_stream,
                        uint32_t tuple_count, AatApplyContext& c) {
        const size_t tuples = size_t(tuple_count == 0 ? 1 : tuple_count);
        size_t action_ix = action_index(entry);

        // CoreText retains an eight-slot circular history and walks it anew for
        // each action list, rather than popping destructively.
        size_t cursor = stack_pos;
        const bool use_x_scale = is_horizontal(c.buffer->direction()) != has_cross_stream;
        while (true) {
            Buffer& buffer = *c.buffer;
            if (buffer.max_ops() <= 0) {
                buffer.index_failed();
                return false;
            }
            buffer.set_max_ops(buffer.max_ops() - 1);
            if (action_ix >= aat.values.size()) return false;
            const int32_t v = int32_t(aat.values[action_ix]);
            // kerx ends a list with a single -1, without popping a glyph.
            if (v == -1) break;
            // The tuple's other values must exist even though only the first is
            // used, which is how upstream rejects a truncated list.
            if (action_ix + tuples - 1 >= aat.values.size()) return false;

            cursor = (cursor + stack.size() - 1) % stack.size();
            const size_t idx = stack[cursor];
            action_ix += tuples;
            if (idx >= buffer.len()) continue;
            buffer.unsafe_to_break(idx, buffer.idx() + 1);

            const int32_t scaled_v = use_x_scale ? c.scale_x(v) : c.scale_y(v);

            bool has_gpos_attachment = false;
            const auto* info = buffer.cur(idx);
            if (info == nullptr || idx >= buffer.glyph_positions().size()) continue;
            GlyphPosition& p = buffer.glyph_positions_mut()[idx];
            const ot::Mask glyph_mask = info->mask;

            if (is_horizontal(buffer.direction())) {
                if (has_cross_stream) {
                    if (v == -0x8000) {
                        p.set_attach_type(0);
                        p.set_attach_chain(0);
                        p.y_offset = 0;
                    } else if (p.attach_type != 0) {
                        p.y_offset = saturating_add_i32(p.y_offset, scaled_v);
                        has_gpos_attachment = true;
                    }
                } else if ((glyph_mask & c.plan->kern_mask) != 0) {
                    p.x_advance = saturating_add_i32(p.x_advance, scaled_v);
                    p.x_offset = saturating_add_i32(p.x_offset, scaled_v);
                }
            } else {
                if (has_cross_stream) {
                    if (v == -0x8000) {
                        p.set_attach_type(0);
                        p.set_attach_chain(0);
                        p.x_offset = 0;
                    } else if (p.attach_type != 0) {
                        p.x_offset = saturating_add_i32(p.x_offset, scaled_v);
                        has_gpos_attachment = true;
                    }
                } else if ((glyph_mask & c.plan->kern_mask) != 0) {
                    if (p.y_offset == 0) {
                        p.y_advance = saturating_add_i32(p.y_advance, scaled_v);
                        p.y_offset = saturating_add_i32(p.y_offset, scaled_v);
                    }
                }
            }

            if (has_gpos_attachment) {
                buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);
            }
        }
        return true;
    }

    /// Port of `Driver1::transition`: push, then act.
    bool transition(const Subtable1& aat, const StateEntry& entry, bool has_cross_stream,
                    uint32_t tuple_count, AatApplyContext& c) {
        // CoreText ignores the kerx Reset flag.
        if (has_push(entry)) {
            stack[stack_pos] = c.buffer->idx();
            stack_pos = (stack_pos + 1) % stack.size();
            depth = std::min(depth + 1, stack.size());
        }
        if (is_actionable(entry) && depth != 0) {
            return perform_action(aat, entry, has_cross_stream, tuple_count, c);
        }
        return true;
    }
};

/// Port of `Driver4`: mark attachment through anchor points or control points.
struct Driver4 {
    bool mark_set = false;
    size_t mark = 0;
    const read_fonts::tables::ankr::Ankr* ankr_table = nullptr;

    /// Port of `Driver4::perform_action`.
    bool perform_action(const Subtable4& aat, const StateEntry& entry, AatApplyContext& c) {
        Buffer& buffer = *c.buffer;
        const int64_t distance = int64_t(mark) - int64_t(buffer.idx());
        const int64_t signed_distance = c.buffer_is_reversed ? -distance : distance;
        // A distance that does not fit the chain field leaves the glyph
        // unattached, as in GPOS.
        if (signed_distance < INT16_MIN || signed_distance > INT16_MAX) {
            if (auto* p = buffer.cur_pos_mut()) p->set_attach_chain(0);
            return true;
        }
        const int16_t attach_chain = int16_t(signed_distance);

        switch (aat.actions.kind) {
            case Subtable4Actions::Kind::AnchorPoints: {
                const size_t action_ix = size_t(action_index(entry)) * 2;
                if (action_ix + 1 >= aat.actions.points.size()) return false;
                const size_t mark_action_ix = aat.actions.points[action_ix];
                const size_t curr_action_ix = aat.actions.points[action_ix + 1];

                auto anchor_of = [&](size_t index, size_t action) -> std::pair<int32_t, int32_t> {
                    if (ankr_table == nullptr) return {0, 0};
                    const auto* info = buffer.cur(index);
                    if (info == nullptr) return {0, 0};
                    const auto points = ankr_table->anchor_points(info->glyph_id);
                    if (!points.has_value() || action >= points->size()) return {0, 0};
                    return {int32_t((*points)[action].x), int32_t((*points)[action].y)};
                };

                const auto [mark_x, mark_y] = anchor_of(mark, mark_action_ix);
                // The current glyph is the buffer's cursor.
                const size_t cur_index = buffer.idx();
                const auto* cur = buffer.cur(0);
                if (cur == nullptr) return false;
                std::pair<int32_t, int32_t> curr_anchor{0, 0};
                if (ankr_table != nullptr) {
                    const auto points = ankr_table->anchor_points(cur->glyph_id);
                    if (points.has_value() && curr_action_ix < points->size()) {
                        curr_anchor = {int32_t((*points)[curr_action_ix].x),
                                       int32_t((*points)[curr_action_ix].y)};
                    }
                }
                (void)cur_index;

                const int32_t x_offset =
                    saturating_sub_i32(c.scale_x(mark_x), c.scale_x(curr_anchor.first));
                const int32_t y_offset =
                    saturating_sub_i32(c.scale_y(mark_y), c.scale_y(curr_anchor.second));
                if (auto* p = buffer.cur_pos_mut()) {
                    p->x_offset = x_offset;
                    p->y_offset = y_offset;
                }
                break;
            }
            case Subtable4Actions::Kind::ControlPointCoords: {
                const size_t action_ix = size_t(action_index(entry)) * 4;
                if (action_ix + 3 >= aat.actions.coords.size()) return false;
                const int32_t mark_x = aat.actions.coords[action_ix];
                const int32_t mark_y = aat.actions.coords[action_ix + 1];
                const int32_t curr_x = aat.actions.coords[action_ix + 2];
                const int32_t curr_y = aat.actions.coords[action_ix + 3];
                const int32_t x_offset = saturating_sub_i32(c.scale_x(mark_x), c.scale_x(curr_x));
                const int32_t y_offset = saturating_sub_i32(c.scale_y(mark_y), c.scale_y(curr_y));
                if (auto* p = buffer.cur_pos_mut()) {
                    p->x_offset = x_offset;
                    p->y_offset = y_offset;
                }
                break;
            }
            case Subtable4Actions::Kind::ControlPoints:
                // Upstream does nothing for bare control points.
                return true;
        }

        const auto base_offset = ot::cross_offset(buffer, mark, c.buffer_is_reversed);
        if (!base_offset.has_value()) return true;
        const bool horizontal = is_horizontal(buffer.direction());
        if (auto* p = buffer.cur_pos_mut()) {
            if (horizontal) {
                p->y_offset = saturating_add_i32(p->y_offset, *base_offset);
            } else {
                p->x_offset = saturating_add_i32(p->x_offset, *base_offset);
            }
            p->set_attach_type(ot::attach_type::MARK);
            p->set_attach_chain(attach_chain);
        }
        buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);
        return true;
    }

    /// Port of `Driver4::transition`: act on the previous mark, then record a
    /// new one if this entry has the mark bit.
    bool transition(const Subtable4& aat, const StateEntry& entry,
                    bool /*has_cross_stream*/, uint32_t /*tuple_count*/, AatApplyContext& c) {
        if (mark_set && is_actionable(entry) && c.buffer->idx() < c.buffer->len()) {
            if (!perform_action(aat, entry, c)) return false;
        }
        if (has_push(entry)) {
            mark_set = true;
            mark = c.buffer->idx();
        }
        return true;
    }
};

/// Port of `apply_state_machine_kerning`, shared by formats 1 and 4.
template <typename Kind, typename Driver>
bool apply_state_machine_kerning(AatApplyContext& c, const Subtable& subtable, const Kind& kind,
                                 const ExtendedStateTable& state_table, Driver& driver) {
    Buffer& buffer = *c.buffer;
    int32_t state = START_OF_TEXT;
    const bool start_state_safe_to_break_eot =
        (c.start_end_safe_to_break & (uint64_t(1) << START_OF_TEXT)) != 0;
    buffer.set_idx(0);

    while (true) {
        uint16_t klass = uint16_t(layout::class_::END_OF_TEXT);
        if (buffer.idx() < buffer.len()) {
            const auto* cur = buffer.cur(0);
            if (cur == nullptr) return false;
            klass = get_class(uint16_t(cur->glyph_id), *c.machine_class_cache, [&](uint16_t glyph) {
                return state_table.class_of(glyph);
            });
        }

        const auto entry_opt = state_table.entry(state, klass);
        if (!entry_opt.has_value()) break;
        const StateEntry entry = *entry_opt;
        const int32_t next_state = entry.new_state;

        // Fast path: start -> start, no action, advancing, same class.
        if (state == START_OF_TEXT && next_state == START_OF_TEXT &&
            start_state_safe_to_break_eot && !is_actionable(entry) && has_advance(entry)) {
            const uint16_t old_class = klass;
            bool done = false;
            while (true) {
                if (!driver.transition(kind, entry, subtable.is_cross_stream(),
                                       subtable.tuple_count, c)) {
                    return false;
                }
                if (buffer.idx() >= buffer.len()) {
                    done = true;
                    break;
                }
                buffer.next_glyph();
                buffer.set_max_ops(buffer.max_ops() - 1);

                uint16_t new_class = uint16_t(layout::class_::END_OF_TEXT);
                if (buffer.idx() < buffer.len()) {
                    const auto* cur = buffer.cur(0);
                    if (cur == nullptr) return false;
                    new_class =
                        get_class(uint16_t(cur->glyph_id), *c.machine_class_cache,
                                  [&](uint16_t glyph) { return state_table.class_of(glyph); });
                }
                if (new_class != old_class) break;
            }
            if (done) break;
            continue;
        }

        // Upstream's four safe-to-break conditions.
        const bool is_safe_to_break =
            !is_actionable(entry) &&
            (state == START_OF_TEXT || (!has_advance(entry) && next_state == START_OF_TEXT) ||
             (c.safe_to_break.has_value() &&
              c.safe_to_break->wouldbe_matches(klass, next_state, has_advance(entry)))) &&
            (state < 64
                 ? (c.start_end_safe_to_break & (uint64_t(1) << state)) != 0
                 : (c.safe_to_break.has_value() ? c.safe_to_break->eot_safe_high(state) : false));

        if (!is_safe_to_break && buffer.backtrack_len() > 0 && buffer.idx() < buffer.len()) {
            buffer.unsafe_to_break_from_outbuffer(buffer.backtrack_len() - 1, buffer.idx() + 1);
        }

        if (!driver.transition(kind, entry, subtable.is_cross_stream(), subtable.tuple_count, c)) {
            return false;
        }

        state = next_state;

        if (buffer.idx() >= buffer.len()) break;
        if (has_advance(entry) || buffer.max_ops() <= 0) buffer.next_glyph();
        buffer.set_max_ops(buffer.max_ops() - 1);
    }
    return true;
}

/// Port of `collect_start_end_safe_to_break` for the extended form.
uint64_t collect_start_end_safe_to_break(const ExtendedStateTable& machine) {
    uint64_t result = 0;
    for (int32_t state = 0; state < 64; ++state) {
        const auto entry = machine.entry(state, uint16_t(layout::class_::END_OF_TEXT));
        const bool bit = !entry.has_value() || !is_actionable(*entry);
        if (bit) result |= uint64_t(1) << state;
    }
    return result;
}

} // namespace

// ---------------------------------------------------------------------------
// KerxSubtableCache
// ---------------------------------------------------------------------------

KerxSubtableCache::KerxSubtableCache(const Subtable& subtable, uint32_t num_glyphs,
                                     SafeToBreakAccel& safe_to_break)
    : subtable(subtable) {
    if (!subtable.kind.has_value()) return;
    const auto& kind = *subtable.kind;

    if (kind.format0.has_value()) {
        // Port of `Subtable0::collect_glyphs`.
        for (const auto& pair : kind.format0->pairs) {
            first_set.insert(pair.left);
            second_set.insert(pair.right);
        }
    } else if (kind.format1.has_value()) {
        const auto glyphs =
            collect_second_glyphs(kind.format1->state_table, num_glyphs);
        if (glyphs.has_value()) {
            second_set = *glyphs;
            second_set_gates = true;
        }
        start_end_safe_to_break = collect_start_end_safe_to_break(kind.format1->state_table);
        safe_to_break_slice = build_extended_safe_to_break(
            safe_to_break, kind.format1->state_table, subtable.body, kerx_is_actionable,
            kerx_can_advance);
        collect_initial_glyphs(kind.format1->state_table, subtable.body, first_set, num_glyphs);
    } else if (kind.format2.has_value()) {
        // Port of `Subtable2::collect_glyphs`: the class lookups' covered ranges.
        {
            U32SetCollector sink(first_set);
            kind.format2->left_offset_table.collect_glyphs(sink, [](uint32_t) { return true; });
        }
        {
            U32SetCollector sink(second_set);
            kind.format2->right_offset_table.collect_glyphs(sink, [](uint32_t) { return true; });
        }
    } else if (kind.format4.has_value()) {
        const auto glyphs =
            collect_second_glyphs(kind.format4->state_table, num_glyphs);
        if (glyphs.has_value()) {
            second_set = *glyphs;
            second_set_gates = true;
        }
        start_end_safe_to_break = collect_start_end_safe_to_break(kind.format4->state_table);
        safe_to_break_slice = build_extended_safe_to_break(
            safe_to_break, kind.format4->state_table, subtable.body, kerx_is_actionable,
            kerx_can_advance);
        collect_initial_glyphs(kind.format4->state_table, subtable.body, first_set, num_glyphs);
    } else if (kind.format6.has_value()) {
        // Port of `Subtable6::collect_glyphs`: both lookups' covered ranges.
        {
            U32SetCollector sink(first_set);
            kind.format6->rows.collect_glyphs(sink, [](uint32_t) { return true; });
        }
        {
            U32SetCollector sink(second_set);
            kind.format6->columns.collect_glyphs(sink, [](uint32_t) { return true; });
        }
    }
    first_digest = set_digest(first_set);
}

size_t KerxSubtableCache::retained_bytes() const {
    return sizeof(KerxSubtableCache) + sizeof(ClassCache) + set_heap_bytes(first_set) +
           set_heap_bytes(second_set) + safe_to_break_slice.accel_bytes();
}

bool KerxSubtableCache::is_state_machine() const {
    if (!subtable.kind.has_value()) return false;
    return subtable.kind->is_format1() || subtable.kind->is_format4();
}

KerxTableCache KerxTableCache::new_(const read_fonts::tables::kerx::Kerx& kerx,
                                    uint32_t num_glyphs) {
    KerxTableCache cache;
    const auto subtables = kerx.subtables();
    cache.subtables.reserve(subtables.size());
    for (const auto& subtable : subtables) {
        cache.subtables.emplace_back(subtable, num_glyphs, cache.safe_to_break);
    }
    return cache;
}

// ---------------------------------------------------------------------------
// apply
// ---------------------------------------------------------------------------

bool apply_kerx(const ShapePlan& plan, const LayoutData& layout, Scale scale, Buffer& buffer) {
    if (layout.aat == nullptr || !layout.aat->kerx_table()) return false;

    AatApplyContext c(plan, layout, scale, buffer);
    buffer.unsafe_to_concat(0, buffer.len());

    c.setup_buffer_glyph_set();
    const auto* cache = layout.aat->kerx_cache();
    if (cache == nullptr) return false;
    c.setup_buffer_digest(cache->subtables.size());

    bool seen_cross_stream = false;
    for (const KerxSubtableCache& subtable_cache : cache->subtables) {
        const Subtable& subtable = subtable_cache.subtable;

        if (is_horizontal(buffer.direction()) != subtable.is_horizontal()) continue;

        // Only simple, in-stream kerning may run alongside GPOS.
        if (plan.apply_gpos &&
            (subtable.is_cross_stream() || subtable_cache.is_state_machine())) {
            continue;
        }

        c.first_set = &subtable_cache.first_set;
        c.first_digest = subtable_cache.first_digest;
        c.second_set = &subtable_cache.second_set;
        c.second_set_gates = subtable_cache.second_set_gates;
        c.machine_class_cache = const_cast<ClassCache*>(&subtable_cache.class_cache);
        c.start_end_safe_to_break = subtable_cache.start_end_safe_to_break;
        c.safe_to_break = safe_to_break_view(cache->safe_to_break, subtable_cache.safe_to_break_slice);

        if (!c.buffer_intersects_machine()) continue;
        if (!c.buffer_intersects_second()) continue;

        const bool reverse = subtable.process_direction() != is_backward(buffer.direction());

        if (!seen_cross_stream && subtable.is_cross_stream()) {
            seen_cross_stream = true;
            auto& positions = buffer.glyph_positions_mut();
            const size_t n = std::min(buffer.len(), positions.size());
            for (size_t i = 0; i < n; ++i) {
                positions[i].set_attach_type(ot::attach_type::CURSIVE);
                positions[i].set_attach_chain(is_forward(buffer.direction()) ? -1 : 1);
            }
        }

        if (!subtable.kind.has_value()) continue;

        if (reverse != c.buffer_is_reversed) c.reverse_buffer();

        const auto& kind = *subtable.kind;
        if (kind.format0.has_value()) {
            if (plan.requested_kerning) {
                apply_simple_kerning(c, subtable,
                                     SimpleFormat0{*kind.format0, subtable.body});
            }
        } else if (kind.format1.has_value()) {
            Driver1 driver;
            if (!apply_state_machine_kerning(c, subtable, *kind.format1,
                                             kind.format1->state_table, driver)) {
                buffer.index_failed();
            }
        } else if (kind.format2.has_value()) {
            if (plan.requested_kerning) {
                apply_simple_kerning(c, subtable, SimpleFormat2{*kind.format2});
            }
        } else if (kind.format4.has_value()) {
            Driver4 driver;
            driver.ankr_table = layout.aat->ankr().has_value() ? &*layout.aat->ankr() : nullptr;
            if (!apply_state_machine_kerning(c, subtable, *kind.format4,
                                             kind.format4->state_table, driver)) {
                buffer.index_failed();
            }
        } else if (kind.format6.has_value()) {
            if (plan.requested_kerning) {
                apply_simple_kerning(c, subtable, SimpleFormat6{*kind.format6});
            }
        }
    }

    if (c.buffer_is_reversed) c.reverse_buffer();


    if (seen_cross_stream &&
        (buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT) != 0) {
        buffer.unsafe_to_break(0, buffer.len());
    }
    return true;
}

} // namespace harfrust::aat
