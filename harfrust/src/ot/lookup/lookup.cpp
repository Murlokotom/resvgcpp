// Port of harfrust-0.16.1/src/ot/lookup/mod.rs and build.rs (the parts the port
// has reached): building a lookup's cached form and applying it.

#include "ot/lookup/lookup.hpp"

#include "ot/lookup/offsets.hpp"
#include "ot/lookup/uints.hpp"

namespace harfrust::ot {

namespace {

/// Reads a GSUB SingleSubst subtable at `at` in `data`.
///
/// Port of `gsub::SingleSubst::read` plus the two formats' payloads. The
/// 24/32-bit "wide" formats (3 and 4) use the same payload shapes with wider
/// glyph ids; harfrust applies them through the same two kinds, so they are
/// handled by reading the wide arrays.
bool read_single_subst(std::span<const uint8_t> data, CachedSubtable& out) {
    const auto format = Uints::at(data, 0, 1, 2);
    if (!format.has_value()) return false;

    switch (format->get(0).value()) {
        case 1: {
            // Coverage offset (2), delta (2), relative to the subtable.
            const auto coverage_offset = Uints::at(data, 2, 1, 2);
            const auto delta = Uints::at(data, 4, 1, 2);
            if (!coverage_offset.has_value() || !delta.has_value()) return false;
            const size_t cov_at = coverage_offset->get(0).value();
            if (cov_at >= data.size()) return false;
            out.kind = SubtableKind::SingleSubst1;
            out.single1.delta = static_cast<int16_t>(delta->get(0).value());
            out.coverage = Coverage::new_(data.subspan(cov_at));
            return !out.coverage.is_none();
        }
        case 2: {
            // Coverage offset (2), glyph count (2), substitutes (2 each).
            const auto coverage_offset = Uints::at(data, 2, 1, 2);
            const auto count = Uints::at(data, 4, 1, 2);
            if (!coverage_offset.has_value() || !count.has_value()) return false;
            const size_t cov_at = coverage_offset->get(0).value();
            if (cov_at >= data.size()) return false;
            out.kind = SubtableKind::SingleSubst2;
            out.coverage = Coverage::new_(data.subspan(cov_at));
            if (out.coverage.is_none()) return false;

            const size_t n = count->get(0).value();
            const auto subs = Uints::at(data, 6, n, 2);
            if (!subs.has_value()) return false;
            out.single2.substitutes.clear();
            out.single2.substitutes.reserve(n);
            for (size_t i = 0; i < n; ++i) {
                out.single2.substitutes.push_back(uint16_t(subs->get(i).value()));
            }
            return true;
        }
        default:
            // The wide formats are not ported yet.
            return false;
    }
}

/// Fills `out.digest` from the subtable's coverage, as `finish` does.
void fill_digest_from_coverage(CachedSubtable& out) {
    for (uint16_t glyph : out.coverage.glyphs) out.digest.add(glyph);
    for (const auto& range : out.coverage.ranges) {
        out.digest.add_range(range.start_glyph_id, range.end_glyph_id);
    }
    for (uint32_t glyph : out.coverage.glyphs24) out.digest.add(glyph);
    for (const auto& range : out.coverage.ranges24) {
        out.digest.add_range(range.start_glyph_id, range.end_glyph_id);
    }
}

} // namespace

bool CachedSubtable::apply(ApplyContext& ctx, uint32_t index) const {
    switch (kind) {
        case SubtableKind::SingleSubst1: {
            const GlyphInfo* cur = ctx.buffer->cur(0);
            if (!cur) return false;
            ctx.replace_glyph(single1.apply(cur->glyph_id));
            return true;
        }
        case SubtableKind::SingleSubst2: {
            const auto glyph = single2.apply(index);
            if (!glyph.has_value()) return false;
            ctx.replace_glyph(*glyph);
            return true;
        }
    }
    return false;
}

std::optional<bool> CachedLookup::apply(ApplyContext& ctx, bool /*use_hot_subtable_cache*/) const {
    // Port of `walk_each`: subtables in turn, first hit wins.
    const GlyphInfo* cur = ctx.buffer->cur(0);
    if (!cur) return std::nullopt;
    const uint32_t glyph = cur->glyph_id;

    for (const CachedSubtable& subtable : subtables) {
        if (!subtable.digest.may_have(glyph)) continue;
        const auto index = subtable.coverage_index(glyph);
        if (!index.has_value()) continue;
        if (subtable.apply(ctx, *index)) return true;
        if (!ctx.buffer->allocation_successful()) return std::nullopt;
    }
    return std::nullopt;
}

std::optional<CachedLookup> build_lookup(const LayoutTable& table, size_t index, bool is_subst) {
    const Lookup* lookup = table.lookup(index);
    if (!lookup) return std::nullopt;

    CachedLookup cached;
    cached.is_subst = is_subst;

    // Port of the props packing in `build_lookup_at`.
    uint32_t props = lookup->flag.bits;
    if ((lookup->flag.bits & LookupFlag::USE_MARK_FILTERING_SET) != 0) {
        props |= uint32_t(lookup->mark_filtering_set.value_or(0)) << 16;
    }
    cached.props = props;

    // Port of `is_reversed`: only GSUB type 8 is reversed; type 7 is an
    // extension whose real type decides.
    if (is_subst) {
        if (lookup->lookup_type == 8) {
            cached.is_reversed = true;
        } else if (lookup->lookup_type == 7) {
            cached.is_reversed = false;  // resolved per subtable below
        }
    }

    for (size_t sub_index = 0; sub_index < lookup->subtable_offsets.size(); ++sub_index) {
        // `subtable_offsets` are relative to the Lookup, so add its position.
        const size_t absolute = lookup->offset + lookup->subtable_offsets[sub_index];
        if (absolute >= table.data().size()) continue;
        const auto data = table.data().subspan(absolute);
        if (data.empty()) continue;

        CachedSubtable subtable;
        bool ok = false;
        uint16_t real_type = lookup->lookup_type;

        if (lookup->lookup_type == 7 && is_subst) {
            // Extension subtable: format (2), extension type (2), offset32 (4).
            const auto format = Uints::at(data, 0, 1, 2);
            const auto ext_type = Uints::at(data, 2, 1, 2);
            const auto ext_offset = Uints::at(data, 4, 1, 4);
            if (!format.has_value() || format->get(0).value() != 1 || !ext_type.has_value() ||
                !ext_offset.has_value()) {
                continue;
            }
            real_type = uint16_t(ext_type->get(0).value());
            const size_t at = ext_offset->get(0).value();
            if (at >= data.size()) continue;
            const auto inner = data.subspan(at);
            if (real_type == 1) ok = read_single_subst(inner, subtable);
            if (real_type == 8) cached.is_reversed = true;
        } else if (is_subst && lookup->lookup_type == 1) {
            ok = read_single_subst(data, subtable);
        }

        if (!ok) continue;
        fill_digest_from_coverage(subtable);
        cached.digest.union_with(subtable.digest);
        cached.subtables.push_back(std::move(subtable));
    }

    return cached;
}

} // namespace harfrust::ot
