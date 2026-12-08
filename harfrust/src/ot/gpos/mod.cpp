// Port of harfrust-0.16.1/src/ot/gpos/mod.rs (the positioning stages).

#include "ot/gpos/mod.hpp"

#include <cstdio>
#include <cstdlib>

#include <algorithm>

#include "ot/apply.hpp"
#include "saturating.hpp"

namespace harfrust::ot {

void position_start(Buffer& buffer) {
    auto& pos = buffer.glyph_positions_mut();
    const size_t len = buffer.len();
    for (size_t i = 0; i < len && i < pos.size(); ++i) {
        pos[i].set_attach_chain(0);
        pos[i].set_attach_type(0);
    }
}

std::vector<std::pair<int64_t, int64_t>> advance_sums(
    const std::vector<GlyphPosition>& pos) {
    const bool has_mark = std::any_of(pos.begin(), pos.end(), [](const GlyphPosition& p) {
        return p.get_attach_chain() != 0 && p.get_attach_type() == attach_type::MARK;
    });
    if (!has_mark) return {};

    std::vector<std::pair<int64_t, int64_t>> sums;
    sums.reserve(pos.size() + 1);
    int64_t x = 0;
    int64_t y = 0;
    sums.emplace_back(x, y);
    for (const GlyphPosition& p : pos) {
        x += int64_t(p.x_advance);
        y += int64_t(p.y_advance);
        sums.emplace_back(x, y);
    }
    return sums;
}

void propagate_attachment_offsets(std::vector<GlyphPosition>& pos,
                                  const std::vector<std::pair<int64_t, int64_t>>& sums,
                                  size_t len, size_t i, Direction direction,
                                  size_t nesting_level) {
    if (i >= pos.size()) return;

    // Adjusts offsets of attached glyphs (both cursive and mark) to accumulate
    // the offset of the glyph they are attached to.
    const int16_t chain = pos[i].get_attach_chain();
    const uint8_t kind = pos[i].get_attach_type();
    pos[i].set_attach_chain(0);

    // `(i as isize + chain) as usize`: a negative result wraps in Rust and then
    // fails the `j >= len` test, so compute it signed and bail the same way.
    const int64_t j_signed = int64_t(i) + int64_t(chain);
    if (j_signed < 0 || uint64_t(j_signed) >= len) return;
    const size_t j = size_t(j_signed);

    if (nesting_level == 0) return;

    if (j < pos.size() && pos[j].get_attach_chain() != 0) {
        // A failure further up the chain still accumulates this glyph below.
        propagate_attachment_offsets(pos, sums, len, j, direction, nesting_level - 1);
    }

    // Read only after the recursion, which updates the parent's offsets.
    if (j >= pos.size()) return;
    const GlyphPosition parent = pos[j];
    GlyphPosition this_pos = pos[i];

    switch (kind) {
        case attach_type::MARK: {
            if (is_horizontal(direction)) {
                this_pos.x_offset = saturating_add_i32(this_pos.x_offset, parent.x_offset);
            } else {
                this_pos.y_offset = saturating_add_i32(this_pos.y_offset, parent.y_offset);
            }

            // `i` is the position of the mark, `j` that of the base. Undo the
            // advances between them as a difference of two running totals, so
            // the cost does not grow with the distance.
            size_t start = 0;
            size_t end = 0;
            int64_t sign = 0;
            if (j < i) {
                // The common case: the mark follows its base, and the only way
                // in OpenType.
                if (is_forward(direction)) {
                    start = j;
                    end = i;
                    sign = -1;
                } else {
                    start = j + 1;
                    end = i + 1;
                    sign = 1;
                }
            } else {
                // `kerx` can attach a mark to a base after it in logical order.
                if (is_forward(direction)) {
                    start = i;
                    end = j;
                    sign = 1;
                } else {
                    start = i + 1;
                    end = j + 1;
                    sign = -1;
                }
            }
            // The Rust code indexes `advance_sums` with `?`, so a missing entry
            // ends the whole function — but only *after* the parent offset was
            // added above, and `advance_sums` is only empty when there is no
            // mark at all. Guard the indexing without losing the accumulated
            // offset.
            if (end <= pos.size() && start < sums.size() && end < sums.size()) {
                const auto [start_x, start_y] = sums[start];
                const auto [end_x, end_y] = sums[end];
                this_pos.x_offset = clamp_i64_to_i32(
                    int64_t(this_pos.x_offset) + sign * (end_x - start_x));
                this_pos.y_offset = clamp_i64_to_i32(
                    int64_t(this_pos.y_offset) + sign * (end_y - start_y));
            }
            break;
        }
        case attach_type::CURSIVE: {
            if (is_horizontal(direction)) {
                this_pos.y_offset = saturating_add_i32(this_pos.y_offset, parent.y_offset);
            } else {
                this_pos.x_offset = saturating_add_i32(this_pos.x_offset, parent.x_offset);
            }
            break;
        }
        default:
            break;
    }
    pos[i] = this_pos;
}

void position_finish_advances(Buffer& /*buffer*/) {
    // Empty upstream: the comment there is `//buffer.assert_gsubgpos_vars();`.
}

void position_finish_offsets(Buffer& buffer) {
    const size_t len = buffer.len();
    const Direction direction = buffer.direction();

    if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_GPOS_ATTACHMENT) == 0) return;

    auto& pos = buffer.glyph_positions_mut();
    const auto sums = advance_sums(pos);

    // https://github.com/harfbuzz/harfbuzz/issues/5514
    if (is_forward(direction)) {
        for (size_t i = 0; i < len && i < pos.size(); ++i) {
            if (pos[i].get_attach_chain() != 0) {
                propagate_attachment_offsets(pos, sums, len, i, direction, MAX_NESTING_LEVEL);
            }
        }
    } else {
        for (size_t i = std::min(len, pos.size()); i != 0; --i) {
            const size_t at = i - 1;
            if (pos[at].get_attach_chain() != 0) {
                propagate_attachment_offsets(pos, sums, len, at, direction,
                                             MAX_NESTING_LEVEL);
            }
        }
    }
}

} // namespace harfrust::ot
