// Port of harfrust-0.16.1/src/aat/kern.rs
//
// `kern` is the pre-`kerx` Apple kerning table, and it is the one AAT table that
// runs a *legacy* state machine (format 1). The rest of the formats are pair
// lookups:
//
//   format 0  a sorted pair list,
//   format 1  a state machine with a kerning stack,
//   format 2  two class tables indexing a value array,
//   format 3  a class-by-class matrix.
//
// Formatting notes that change output:
//  * a pair kerning value is split *between* the two glyphs (`kern1 = kern >> 1`,
//    `kern2 = kern - kern1`), so an odd value lands one unit more on the second
//    glyph;
//  * the value is scaled before splitting, and the halves are added to advances
//    and offsets with saturation;
//  * a cross-stream pair moves the second glyph only, by an offset, and never
//    touches advances;
//  * the state machine applies a whole stack of pending adjustments on one
//    entry, terminating on an odd value.
//
// `SafeToBreak` only sets glyph flags, never positions, so the port keeps it
// faithful without it being able to change a rendered pixel.

#include "aat/kern.hpp"

#include <algorithm>
#include <optional>
#include <vector>

#include "aat/common.hpp"
#include "aat/layout.hpp"
#include "buffer.hpp"
#include "ot/apply.hpp"
#include "ot/gpos/mod.hpp"
#include "saturating.hpp"
#include "scale.hpp"
#include "tables/kern.hpp"

namespace harfrust::aat {

namespace {

using read_fonts::tables::aat::StateEntry;
using read_fonts::tables::aat::StateTable;
using read_fonts::tables::kern::Encoding;
using read_fonts::tables::kern::Subtable;
using read_fonts::tables::kern::Subtable2;
using read_fonts::tables::kern::Subtable3;
using read_fonts::tables::kern::SubtableFormat;

/// Port of `KernStateEntryExt::is_action_initiable`: flag bit 15.
bool is_action_initiable(const StateEntry& entry) { return (entry.flags & 0x8000) != 0; }
/// Port of `is_actionable` / `has_offset`: any value offset bits.
bool is_actionable(const StateEntry& entry) { return (entry.flags & 0x3FFF) != 0; }
/// Port of `value_offset`.
uint16_t value_offset(const StateEntry& entry) { return uint16_t(entry.flags & 0x3FFF); }
/// Port of `has_advance`: bit 14 clear.
bool has_advance(const StateEntry& entry) { return (entry.flags & 0x4000) == 0; }
/// Port of `has_push`: bit 15.
bool has_push(const StateEntry& entry) { return (entry.flags & 0x8000) != 0; }

/// Port of the `EntryPredicate` wrappers the accelerators take.
bool legacy_is_actionable(const StateEntry& e) { return is_actionable(e); }
bool legacy_can_advance(const StateEntry& e) { return has_advance(e); }

/// Port of `kern::get_class`: the cached class of a glyph.
///
/// A glyph id past `u16` is out of bounds, not the deleted-glyph class; a
/// legacy class table is indexed by a 16-bit glyph id, so truncating would alias
/// it onto a different glyph.
uint8_t kern_get_class(const StateTable& machine, uint32_t glyph_id, ClassCache& cache) {
    if (const auto klass = cache.get(glyph_id); klass.has_value()) return uint8_t(*klass);
    uint8_t klass = 1;  // class::OUT_OF_BOUNDS
    if (glyph_id <= 0xFFFF) {
        const auto found = machine.class_of(glyph_id);
        if (found.has_value()) klass = *found;
    }
    cache.set(glyph_id, klass);
    return klass;
}

/// Port of `CollectGlyphs` for the two simple subtable shapes plus the
/// state-table class table.
void collect_class_glyphs(const read_fonts::tables::aat::StateTable& machine, U32Set& set,
                          uint32_t /*num_glyphs*/, const std::function<bool(uint8_t)>& filter) {
    // Port of `ClassSubtable`'s `collect_glyphs_filtered`: walk the covered
    // range, inserting the glyphs whose class the filter accepts.
    const uint32_t n = uint32_t(machine.class_count());
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t gid = uint32_t(machine.class_first_glyph()) + i;
        const auto klass = machine.class_at(i);
        if (!klass.has_value()) break;
        if (filter(*klass)) set.insert(gid);
    }
}

/// Port of `collect_initial_glyphs`: the glyphs whose class triggers an action
/// from the start state.
void collect_initial_glyphs(const StateTable& machine, U32Set& glyphs,
                            uint32_t /*num_glyphs*/) {
    U32Set classes;
    const size_t n_classes = machine.state_size();
    for (size_t i = 0; i < n_classes; ++i) {
        const auto entry = machine.entry(START_OF_TEXT, uint8_t(i));
        if (!entry.has_value()) continue;
        if (entry->new_state == START_OF_TEXT && !is_action_initiable(*entry) &&
            !is_actionable(*entry)) {
            continue;
        }
        classes.insert(uint32_t(i));
    }

    const auto filter = [&classes](uint8_t klass) { return classes.contains(uint32_t(klass)); };

    if (filter(uint8_t(layout::class_::DELETED_CLASS))) glyphs.insert(layout::DELETED_GLYPH);

    collect_class_glyphs(machine, glyphs, 0, filter);
}

} // namespace

// ---------------------------------------------------------------------------
// KernSubtableCache
// ---------------------------------------------------------------------------

KernSubtableCache::KernSubtableCache(const Subtable& subtable, uint32_t num_glyphs,
                                     SafeToBreakAccel& safe_to_break)
    : subtable(subtable) {
    switch (subtable.format) {
        case 0: {
            if (subtable.format0.has_value()) {
                PairFilter filter;
                for (const auto& pair : subtable.format0->pairs) {
                    first_set.insert(pair.left);
                    second_set.insert(pair.right);
                    filter.insert(pair.left, pair.right);
                }
                pair_filter = filter;
            }
            break;
        }
        case 1: {
            const auto machine = StateTable::read(subtable.state_table_data);
            if (machine.has_value()) {
                class_cache.emplace();
                start_end_safe_to_break = collect_start_end_safe_to_break(*machine);
                this->safe_to_break_slice = build_legacy_safe_to_break(
                    safe_to_break, *machine, legacy_is_actionable, legacy_can_advance);
                collect_initial_glyphs(*machine, first_set, num_glyphs);
            }
            break;
        }
        case 2: {
            if (subtable.format2.has_value()) {
                // Port of `Subtable2::collect_glyphs`: the class tables cover a
                // consecutive glyph range each.
                const auto& left = subtable.format2->left_offset_table;
                const uint32_t first = left.first_glyph;
                const uint32_t count = uint32_t(left.offsets.size());
                if (count > 0) first_set.insert_range(first, first + count - 1);
                const auto& right = subtable.format2->right_offset_table;
                const uint32_t rfirst = right.first_glyph;
                const uint32_t rcount = uint32_t(right.offsets.size());
                if (rcount > 0) second_set.insert_range(rfirst, rfirst + rcount - 1);
            }
            break;
        }
        case 3: {
            if (subtable.format3.has_value()) {
                // Port of `Subtable3::collect_glyphs`: the whole glyph range.
                const uint32_t count = subtable.format3->glyph_count;
                if (count > 0) {
                    first_set.insert_range(0, count - 1);
                    second_set.insert_range(0, count - 1);
                }
            }
            break;
        }
        default: break;
    }
    first_digest = set_digest(first_set);
}

size_t KernSubtableCache::retained_bytes() const {
    return sizeof(KernSubtableCache) + sizeof(ClassCache) +
           (pair_filter.has_value() ? sizeof(PairFilter) : 0) + set_heap_bytes(first_set) +
           set_heap_bytes(second_set) + safe_to_break_slice.accel_bytes();
}

KernTableCache KernTableCache::new_(const read_fonts::tables::kern::Kern& kern,
                                       uint32_t num_glyphs) {
    KernTableCache cache;
    const auto subtables = kern.subtables();
    cache.subtables.reserve(subtables.size());
    for (const auto& subtable : subtables) {
        cache.subtables.emplace_back(subtable, num_glyphs, cache.safe_to_break);
    }
    return cache;
}

// ---------------------------------------------------------------------------
// pair kerning
// ---------------------------------------------------------------------------

void apply_pair_kerning(std::vector<GlyphPosition>& pos, size_t i, size_t j, int32_t kern,
                        bool horizontal, bool cross_stream, Scale scale) {
    if (cross_stream && kern == -0x8000) {
        if (j >= pos.size()) return;
        pos[j].set_attach_type(0);
        pos[j].set_attach_chain(0);
        if (horizontal) {
            pos[j].y_offset = 0;
        } else {
            pos[j].x_offset = 0;
        }
        return;
    }
    const int32_t scaled = (horizontal != cross_stream) ? scale.scale_x(kern) : scale.scale_y(kern);
    if (cross_stream) {
        if (j >= pos.size()) return;
        if (horizontal) {
            pos[j].y_offset = scaled;
        } else {
            pos[j].x_offset = scaled;
        }
        return;
    }
    // The value is split across the two glyphs: the first gets the floor half,
    // the second the remainder, so an odd value favours the second glyph.
    const int32_t kern1 = scaled >> 1;
    const int32_t kern2 = scaled - kern1;
    if (i >= pos.size() || j >= pos.size()) return;
    if (horizontal) {
        pos[i].x_advance = saturating_add_i32(pos[i].x_advance, kern1);
    } else {
        pos[i].y_advance = saturating_add_i32(pos[i].y_advance, kern1);
    }
    if (horizontal) {
        pos[j].x_advance = saturating_add_i32(pos[j].x_advance, kern2);
        pos[j].x_offset = saturating_add_i32(pos[j].x_offset, kern2);
    } else {
        pos[j].y_advance = saturating_add_i32(pos[j].y_advance, kern2);
        pos[j].y_offset = saturating_add_i32(pos[j].y_offset, kern2);
    }
}

namespace {

/// Port of `machine_kern`: the shared pair walk for formats 0, 2 and 3.
///
/// Upstream builds an `ApplyContext` with `IGNORE_MARKS` and uses a
/// `SkippingIterator` to find the next non-mark, kerning-masked glyph. The port
/// does the same, including the "next glyph is already an ordinary match"
/// shortcut that avoids the iterator in the common case.
template <typename KerningFn>
void machine_kern(const LayoutData& layout, Scale scale, Buffer& buffer, ot::Mask kern_mask,
                  bool cross_stream, KerningFn&& get_kerning) {
    buffer.unsafe_to_concat(0, buffer.len());

    const ot::LayoutData apply_layout{layout.ot, layout.units_per_em};
    ot::ApplyContext ctx(ot::LayoutTableKind::Gpos, apply_layout, scale, buffer);
    ctx.set_lookup_mask(kern_mask);
    ctx.lookup_props = ot::lookup_flags::IGNORE_MARKS;
    ctx.update_matchers();

    auto& buf = *ctx.buffer;
    const bool horizontal = is_horizontal(buf.direction());
    size_t i = 0;
    ot::SkippingIterator iter(ctx, false, ot::MatchFn{});

    // `i` and `j` are absolute indices into the glyph array, as upstream's
    // `info.get(i)` is; `cur()` would offset them by the cursor, which GSUB
    // leaves at the run's end.
    const auto* infos = &buf.glyph_infos();
    while (i < buf.len()) {
        const auto info_i = i < infos->size() ? &(*infos)[i] : nullptr;
        if (info_i == nullptr || (info_i->mask & kern_mask) == 0) {
            ++i;
            continue;
        }

        // With IgnoreMarks and no match function, an enabled ordinary glyph is
        // an immediate match; let the iterator handle everything else.
        const size_t next = i + 1;
        const auto info_next =
            next < buf.len() && next < infos->size() ? &(*infos)[next] : nullptr;
        size_t j = 0;
        if (info_next != nullptr && (info_next->mask & kern_mask) != 0 && !info_next->is_mark() &&
            !info_next->is_default_ignorable()) {
            j = next;
        } else {
            iter.reset_fast(i);
            size_t unsafe_to = 0;
            if (!iter.next(&unsafe_to)) {
                i = unsafe_to;
                continue;
            }
            j = iter.index();
        }

        const auto* first = i < infos->size() ? &(*infos)[i] : nullptr;
        const auto* second = j < infos->size() ? &(*infos)[j] : nullptr;
        if (first == nullptr || second == nullptr) {
            i = j;
            continue;
        }
        const int32_t kern = get_kerning(first->glyph_id, second->glyph_id);
        if (kern != 0) {
            apply_pair_kerning(buf.glyph_positions_mut(), i, j, kern, horizontal, cross_stream,
                               scale);
            if (cross_stream) {
                buf.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT);
            }
            buf.unsafe_to_break(i, j + 1);
        }

        i = j;
    }
}

/// Port of `StateMachineDriver`: the kerning stack.
struct StateMachineDriver {
    std::array<size_t, 8> stack{};
    size_t depth = 0;
};

/// Port of `state_machine_transition`.
///
/// `entry.has_offset()` means an adjustment: pop the stack, applying one value
/// per popped glyph, until a value has its low bit set.
void state_machine_transition(AatApplyContext& c, const StateTable& subtable,
                              const StateEntry& entry, bool is_cross_stream,
                              StateMachineDriver& driver) {
    const Scale scale = c.scale;
    Buffer& buffer = *c.buffer;
    const bool use_x_scale = is_horizontal(buffer.direction()) != is_cross_stream;
    const ot::Mask kern_mask = c.plan->kern_mask;

    if (has_push(entry)) {
        if (driver.depth < driver.stack.size()) {
            driver.stack[driver.depth] = buffer.idx();
            driver.depth += 1;
        } else {
            driver.depth = 0;  // "Probably not what CoreText does, but better?"
        }
    }

    if (!is_actionable(entry) || driver.depth == 0) return;

    uint16_t offset = value_offset(entry);
    int16_t value = 0;
    {
        const auto read = subtable.read_value_i16(offset);
        if (!read.has_value()) {
            driver.depth = 0;
            return;
        }
        value = *read;
    }

    // "Each pops one glyph from the kerning stack and applies the kerning value
    // to it. The end of the list is marked by an odd value..." - Apple's `kern`
    // spec. The port keeps that loop shape.
    bool last = false;
    while (!last && driver.depth != 0) {
        driver.depth -= 1;
        const size_t idx = driver.stack[driver.depth];
        int32_t v = value;
        offset = uint16_t(offset + 2);  // wrapping, as upstream
        value = subtable.read_value_i16(offset).value_or(0);
        if (idx >= buffer.len()) continue;

        last = (v & 1) != 0;
        v &= ~1;
        const int32_t scaled_v = use_x_scale ? scale.scale_x(v) : scale.scale_y(v);

        bool has_gpos_attachment = false;
        const auto* info = buffer.cur(idx);
        if (info == nullptr || idx >= buffer.glyph_positions().size()) continue;
        auto& positions = buffer.glyph_positions_mut();
        GlyphPosition& p = positions[idx];
        const ot::Mask glyph_mask = info->mask;

        if (is_horizontal(buffer.direction())) {
            if (is_cross_stream) {
                // Undocumented in the spec but described in the `kern` example:
                // -0x8000 clears the attachment instead of offsetting it.
                if (v == -0x8000) {
                    p.set_attach_type(0);
                    p.set_attach_chain(0);
                    p.y_offset = 0;
                } else if (p.attach_type != 0) {
                    p.y_offset = saturating_add_i32(p.y_offset, scaled_v);
                    has_gpos_attachment = true;
                }
            } else if ((glyph_mask & kern_mask) != 0) {
                p.x_advance = saturating_add_i32(p.x_advance, scaled_v);
                p.x_offset = saturating_add_i32(p.x_offset, scaled_v);
            }
        } else {
            if (is_cross_stream) {
                // CoreText doesn't do cross-stream kerning in vertical; the
                // port's upstream does.
                if (v == -0x8000) {
                    p.set_attach_type(0);
                    p.set_attach_chain(0);
                    p.x_offset = 0;
                } else if (p.attach_type != 0) {
                    p.x_offset = saturating_add_i32(p.x_offset, scaled_v);
                    has_gpos_attachment = true;
                }
            } else if ((glyph_mask & kern_mask) != 0) {
                // Vertical non-cross-stream only applies when the glyph has no
                // offset yet, so a second subtable does not stack.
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
}

/// Port of `apply_state_machine_kerning`: the format 1 driver.
bool apply_state_machine_kerning(AatApplyContext& c, const StateTable& subtable,
                                 bool is_cross_stream) {
    StateMachineDriver driver;
    int32_t state = START_OF_TEXT;
    const bool start_state_safe_to_break_eot =
        (c.start_end_safe_to_break & (uint64_t(1) << START_OF_TEXT)) != 0;
    Buffer& buffer = *c.buffer;
    buffer.set_idx(0);

    while (true) {
        uint8_t klass = uint8_t(layout::class_::END_OF_TEXT);
        if (buffer.idx() < buffer.len()) {
            const auto* cur = buffer.cur(0);
            if (cur == nullptr) return true;
            klass = kern_get_class(subtable, cur->glyph_id, *c.machine_class_cache);
        }

        const auto entry_opt = subtable.entry(state, klass);
        if (!entry_opt.has_value()) break;
        const StateEntry entry = *entry_opt;
        const int32_t next_state = entry.new_state;

        // Fast path: start -> start, no action, advancing, same class. This is
        // the shape of a run of glyphs the machine does not touch.
        if (state == START_OF_TEXT && next_state == START_OF_TEXT &&
            start_state_safe_to_break_eot && !is_actionable(entry) && has_advance(entry)) {
            const uint8_t old_class = klass;
            bool done = false;
            while (true) {
                state_machine_transition(c, subtable, entry, is_cross_stream, driver);
                if (buffer.idx() >= buffer.len()) {
                    done = true;
                    break;
                }
                buffer.set_max_ops(buffer.max_ops() - 1);
                buffer.next_glyph();

                uint8_t new_class = uint8_t(layout::class_::END_OF_TEXT);
                if (buffer.idx() < buffer.len()) {
                    const auto* cur = buffer.cur(0);
                    new_class = cur == nullptr
                                    ? uint8_t(layout::class_::END_OF_TEXT)
                                    : kern_get_class(subtable, cur->glyph_id,
                                                     *c.machine_class_cache);
                }
                if (new_class != old_class) break;
            }
            if (done) break;
            continue;
        }

        // Upstream's four conditions for "safe to break before this glyph".
        const bool is_safe_to_break =
            // 1: no action in this transition
            !is_actionable(entry) &&
            // 2: same result if we broke before the current glyph
            (state == START_OF_TEXT ||
             (!has_advance(entry) && next_state == START_OF_TEXT) ||
             (c.safe_to_break.has_value() &&
              c.safe_to_break->wouldbe_matches(uint16_t(klass), next_state, has_advance(entry)))) &&
            // 3: no end-of-text action can fire after the previous glyph
            (state < 0
                 ? [&] {
                       const auto eot = subtable.entry(state, uint8_t(layout::class_::END_OF_TEXT));
                       return !eot.has_value() || !is_actionable(*eot);
                   }()
                 : (state < 64 ? (c.start_end_safe_to_break & (uint64_t(1) << state)) != 0
                               : (c.safe_to_break.has_value()
                                      ? c.safe_to_break->eot_safe_high(state)
                                      : false)));

        if (!is_safe_to_break && buffer.backtrack_len() > 0 && buffer.idx() < buffer.len()) {
            buffer.unsafe_to_break_from_outbuffer(buffer.backtrack_len() - 1, buffer.idx() + 1);
        }

        state_machine_transition(c, subtable, entry, is_cross_stream, driver);

        state = next_state;

        if (buffer.idx() >= buffer.len()) break;

        buffer.set_max_ops(buffer.max_ops() - 1);
        if (has_advance(entry) || buffer.max_ops() <= 0) buffer.next_glyph();
    }
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// apply
// ---------------------------------------------------------------------------

bool apply_kern(const ShapePlan& plan, const LayoutData& layout, Scale scale, Buffer& buffer) {
    if (layout.aat == nullptr || layout.aat->kern_table() == nullptr) return false;
    const auto* kern_cache = layout.aat->kern_cache();
    if (kern_cache == nullptr) return false;
    const auto& cache = *kern_cache;

    AatApplyContext c(plan, layout, scale, buffer);

    // A single intersection can stop at the first matching input glyph.
    if (cache.subtables.size() > 1) c.setup_buffer_glyph_set();
    c.setup_buffer_digest(cache.subtables.size());

    bool seen_cross_stream = false;
    for (const KernSubtableCache& subtable_cache : cache.subtables) {
        const Subtable& subtable = subtable_cache.subtable;

        if (subtable.is_vertical() == is_horizontal(buffer.direction())) continue;

        // Only simple, in-stream kerning may run alongside GPOS.
        if (plan.apply_gpos && (subtable.is_cross_stream() || subtable.format == 1)) continue;

        c.first_set = &subtable_cache.first_set;
        c.first_digest = subtable_cache.first_digest;
        c.second_set = &subtable_cache.second_set;
        c.machine_class_cache = subtable_cache.class_cache.has_value()
                                    ? const_cast<ClassCache*>(&*subtable_cache.class_cache)
                                    : nullptr;
        c.start_end_safe_to_break = subtable_cache.start_end_safe_to_break;
        c.safe_to_break = safe_to_break_view(cache.safe_to_break, subtable_cache.safe_to_break_slice);

        if (!c.buffer_intersects_machine()) continue;

        const bool reverse = is_backward(buffer.direction());
        const bool is_cross_stream = subtable.is_cross_stream();

        if (!seen_cross_stream && is_cross_stream) {
            seen_cross_stream = true;
            // Attach all glyphs into a chain, so the cross-stream offsets have
            // something to hang from. `HAS_GPOS_ATTACHMENT` is deliberately not
            // set: a non-zero attachment is what makes post-positioning run.
            auto& positions = buffer.glyph_positions_mut();
            const size_t n = std::min(buffer.len(), positions.size());
            for (size_t i = 0; i < n; ++i) {
                positions[i].set_attach_type(ot::attach_type::CURSIVE);
                positions[i].set_attach_chain(is_forward(buffer.direction()) ? -1 : 1);
            }
        }

        if (reverse != c.buffer_is_reversed) c.reverse_buffer();

        if (subtable.format == 0) {
            if (plan.requested_kerning && subtable.format0.has_value()) {
                const Subtable* st = &subtable;
                const auto& first_set = subtable_cache.first_set;
                const auto& second_set = subtable_cache.second_set;
                const auto& filter = subtable_cache.pair_filter;
                machine_kern(layout, scale, buffer, plan.kern_mask, is_cross_stream,
                             [&](uint32_t left, uint32_t right) -> int32_t {
                                 const bool possible =
                                     filter.has_value() && (left | right) < 256
                                         ? filter->may_contain(left, right)
                                         : (first_set.contains(left) &&
                                            second_set.contains(right));
                                 if (!possible) return 0;
                                 return st->kerning(left, right).value_or(0);
                             });
            }
        } else if (subtable.format == 1) {
            const auto machine = StateTable::read(subtable.state_table_data);
            if (machine.has_value()) {
                if (!apply_state_machine_kerning(c, *machine, is_cross_stream)) {
                    buffer.index_failed();
                }
            }
        } else if (subtable.format == 2) {
            if (plan.requested_kerning && subtable.format2.has_value()) {
                const Subtable* st = &subtable;
                machine_kern(layout, scale, buffer, plan.kern_mask, is_cross_stream,
                             [&](uint32_t left, uint32_t right) -> int32_t {
                                 return st->kerning(left, right).value_or(0);
                             });
            }
        } else if (subtable.format == 3) {
            if (plan.requested_kerning && subtable.format3.has_value()) {
                const Subtable* st = &subtable;
                machine_kern(layout, scale, buffer, plan.kern_mask, is_cross_stream,
                             [&](uint32_t left, uint32_t right) -> int32_t {
                                 return st->kerning(left, right).value_or(0);
                             });
            }
        }
    }
    if (c.buffer_is_reversed) c.reverse_buffer();

    // Cross-stream offsets propagate beyond the matched pairs.
    if (seen_cross_stream &&
        (buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT) != 0) {
        buffer.unsafe_to_break(0, buffer.len());
    }
    return true;
}

} // namespace harfrust::aat
