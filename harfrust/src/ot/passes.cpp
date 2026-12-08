// Port of harfrust-0.16.1/src/ot/layout.rs's pass loops.
//
// `apply_forward`/`apply_backward` are where a lookup stops being a data
// structure and starts walking the buffer. They are small but load-bearing: the
// candidate scan uses the lookup digest, the mask and the glyph-property check
// together, and the forward pass must advance the output cursor exactly as far
// as it consumed, or the next rebuild of the buffer loses glyphs.

#include "ot/passes.hpp"

#include <cstdio>
#include <cstdlib>

namespace harfrust::ot {

bool apply_forward(ApplyContext& ctx, const CachedLookup& lookup) {
    bool ret = false;

    // Loop-invariant: nested lookups save and restore lookup_props and the
    // lookup mask (see ApplyContext::recurse), so these can be hoisted.
    const OtData& ot = *ctx.layout.ot;
    const Mask lookup_mask = ctx.lookup_mask();
    const uint32_t lookup_props = ctx.lookup_props;

    while (ctx.buffer->allocation_successful()) {
        const size_t idx = ctx.buffer->idx();
        const auto& infos = ctx.buffer->glyph_infos();
        // Only the live prefix is the buffer: `info_` can be longer than `len_`
        // because growing the arrays keeps spare slots, and Rust's `info.len()`
        // never exceeds `len` after `sync`.
        const size_t live = std::min(infos.size(), ctx.buffer->len());
        size_t j = idx;
        while (j < live) {
            const GlyphInfo& info = infos[j];
            if (lookup.digest.may_have(info.glyph_id) && (info.mask & lookup_mask) != 0 &&
                check_glyph_property(ot, info, lookup_props)) {
                break;
            }
            j += 1;
        }
        if (j == live && live < infos.size()) j = live;

        if (j > idx) ctx.buffer->next_glyphs(j - idx);
        if (ctx.buffer->idx() >= ctx.buffer->len()) break;

        if (lookup.apply(ctx, false).has_value()) {
            ret = true;
        } else {
            ctx.buffer->next_glyph();
        }
    }

    return ret;
}

bool apply_backward(ApplyContext& ctx, const CachedLookup& lookup) {
    bool ret = false;
    // Loop-invariant hoisting as in apply_forward; reverse lookups don't
    // recurse, and in-place application cannot change the buffer length.
    const OtData& ot = *ctx.layout.ot;
    const Mask lookup_mask = ctx.lookup_mask();
    const uint32_t lookup_props = ctx.lookup_props;

    while (true) {
        // `rposition` over `info[..=idx]`.
        const auto& infos = ctx.buffer->glyph_infos();
        std::optional<size_t> candidate;
        if (ctx.buffer->idx() < infos.size()) {
            for (size_t k = ctx.buffer->idx() + 1; k != 0; --k) {
                const GlyphInfo& info = infos[k - 1];
                if (lookup.digest.may_have(info.glyph_id) && (info.mask & lookup_mask) != 0 &&
                    check_glyph_property(ot, info, lookup_props)) {
                    candidate = k - 1;
                    break;
                }
            }
        }

        if (!candidate.has_value()) {
            ctx.buffer->set_idx(0);
            break;
        }

        const size_t idx = *candidate;
        ctx.buffer->set_idx(idx);
        if (lookup.apply(ctx, false).has_value()) ret = true;

        if (!ctx.buffer->allocation_successful()) break;

        if (idx == 0) break;
        ctx.buffer->set_idx(idx - 1);
    }
    return ret;
}

bool apply_string(ApplyContext& ctx, const CachedLookup& lookup) {
    if (ctx.buffer->is_empty() || ctx.lookup_mask() == 0) return false;

    // Lookups can share subtables, features can share lookups, and each stage
    // applies its lookups anew, so the number of passes over the buffer is not
    // bounded by the font size. Charge each pass for walking the buffer, even
    // if it ends up applying at no glyph. Skipping a glyph is cheap, hence the
    // division. Same as HarfBuzz's apply_string().
    if (!ctx.buffer->charge_ops(ctx.buffer->len() / 16)) return false;

    bool ret;
    ctx.lookup_props = lookup.props_bits();
    ctx.update_matchers();

    if (!lookup.is_reverse()) {
        // in/out forward substitution/positioning
        if (!is_in_place(ctx.table_index)) ctx.buffer->clear_output();
        ctx.buffer->set_idx(0);
        ret = apply_forward(ctx, lookup);

        if (!is_in_place(ctx.table_index)) ctx.buffer->sync();
    } else {
        // in-place backward substitution/positioning
        ctx.buffer->set_idx(ctx.buffer->len() - 1);
        ret = apply_backward(ctx, lookup);
    }
    return ret;
}

} // namespace harfrust::ot
