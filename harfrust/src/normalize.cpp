// Port of harfrust-0.16.1/src/normalize.rs

#include "normalize.hpp"

#include <algorithm>
#include <array>

namespace harfrust::normalize {

namespace {

using unicode::Codepoint;

/// Port of `output_char`: emits `unichar` with the given glyph.
bool output_char(Buffer& buffer, uint32_t unichar, uint32_t glyph) {
    const GlyphInfo* cur = buffer.cur(0);
    if (!cur) return false;
    GlyphInfo info = *cur;
    info.glyph_id = unichar;
    info.set_normalizer_glyph_index(glyph);
    buffer.output_info(info);
    return true;
}

/// Port of `next_char`: emits `glyph` for the current character and advances.
bool next_char(Buffer& buffer, uint32_t glyph) {
    const GlyphInfo* cur = buffer.cur(0);
    if (!cur) return false;
    GlyphInfo info = *cur;
    info.set_normalizer_glyph_index(glyph);
    buffer.output_info(info);
    buffer.skip_glyph();
    return true;
}

/// Port of `skip_char`.
void skip_char(Buffer& buffer) { buffer.skip_glyph(); }

/// Port of `decompose`: returns 0 when it did not decompose, else the number of
/// resulting characters.
uint32_t decompose(const NormalizeContext& ctx, bool shortest, uint32_t ab) {
    const auto decomposed = ctx.decompose(ctx, ab);
    if (!decomposed.has_value()) return 0;
    const uint32_t a = decomposed->first;
    const uint32_t b = decomposed->second;

    const auto a_glyph = ctx.nominal_glyph(a);
    std::optional<uint32_t> b_glyph;
    if (b != 0) {
        b_glyph = ctx.nominal_glyph(b);
        if (!b_glyph.has_value()) return 0;
    }

    if (a_glyph.has_value()) {
        if (shortest) {
            // Output a and b.
            output_char(*ctx.buffer, a, *a_glyph);
            if (b_glyph.has_value()) {
                output_char(*ctx.buffer, b, *b_glyph);
                return 2;
            }
            return 1;
        }
    }

    const uint32_t ret = decompose(ctx, shortest, a);
    if (ret != 0) {
        if (b_glyph.has_value()) {
            output_char(*ctx.buffer, b, *b_glyph);
            return ret + 1;
        }
        return ret;
    }

    if (a_glyph.has_value()) {
        output_char(*ctx.buffer, a, *a_glyph);
        if (b_glyph.has_value()) {
            output_char(*ctx.buffer, b, *b_glyph);
            return 2;
        }
        return 1;
    }

    return 0;
}

/// Port of `decompose_current_character`.
bool decompose_current_character(const NormalizeContext& ctx, bool shortest) {
    Buffer& buffer = *ctx.buffer;
    const GlyphInfo* cur = buffer.cur(0);
    if (!cur) return false;
    const uint32_t u = cur->glyph_id;
    const auto glyph = ctx.nominal_glyph(u);

    if (glyph.has_value() && shortest) {
        next_char(buffer, *glyph);
        return true;
    }

    if (decompose(ctx, shortest, u) > 0) {
        skip_char(buffer);
        return true;
    }

    if (glyph.has_value()) {
        next_char(buffer, *glyph);
        return true;
    }

    if (buffer.cur(0) && buffer.cur(0)->is_unicode_space()) {
        const uint8_t space_type =
            unicode::char_ext::space_fallback(u);
        if (space_type != unicode::space_fallback::NOT_SPACE) {
            std::optional<uint32_t> space_glyph = ctx.nominal_glyph(0x0020);
            if (!space_glyph.has_value()) space_glyph = buffer.invisible_glyph();
            if (space_glyph.has_value()) {
                GlyphInfo* mutable_cur = buffer.cur_mut(0);
                if (!mutable_cur) return false;
                mutable_cur->set_unicode_space_fallback_type(space_type);
                next_char(buffer, *space_glyph);
                buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_SPACE_FALLBACK);
                return true;
            }
        }
    }

    // U+2011 is the only sensible no-break version of another character that is
    // not a space; the space ones are handled above.
    if (u == 0x2011) {
        if (const auto other = ctx.nominal_glyph(0x2010); other.has_value()) {
            next_char(buffer, *other);
            return true;
        }
    }

    // Use the not-found glyph if decomposition and character fallbacks failed.
    next_char(buffer, buffer.not_found_glyph());
    return true;
}

/// Port of `handle_variation_selector_cluster`.
bool handle_variation_selector_cluster(const NormalizeContext& ctx, size_t end) {
    Buffer& buffer = *ctx.buffer;
    while (buffer.idx() + 1 < end && buffer.allocation_successful()) {
        const GlyphInfo* cur0 = buffer.cur(0);
        const GlyphInfo* cur1 = buffer.cur(1);
        if (!cur0 || !cur1) return false;
        if (unicode::char_ext::is_variation_selector(cur1->glyph_id)) {
            const uint32_t base = cur0->glyph_id;
            const uint32_t selector = cur1->glyph_id;
            if (const auto glyph_id = ctx.variation_glyph(base, selector);
                glyph_id.has_value()) {
                GlyphInfo* mutable_cur = buffer.cur_mut(0);
                if (!mutable_cur) return false;
                mutable_cur->set_normalizer_glyph_index(*glyph_id);
                const uint32_t unicode = buffer.cur(0)->glyph_id;
                buffer.replace_glyphs(2, 1, std::span<const uint32_t>(&unicode, 1));
            } else {
                // Pass the two characters on separately and let GSUB do its
                // magic.
                next_char(buffer, buffer.cur(0)->glyph_id);
                buffer.or_scratch_flags(
                    Buffer::SCRATCH_FLAG_HAS_VARIATION_SELECTOR_FALLBACK);

                if (GlyphInfo* mutable_cur = buffer.cur_mut(0)) {
                    mutable_cur->set_variation_selector(true);
                    if (buffer.not_found_variation_selector_glyph().has_value()) {
                        mutable_cur->clear_default_ignorable();
                    }
                }
                next_char(buffer, buffer.cur(0)->glyph_id);
            }

            // Skip any further variation selectors.
            while (buffer.idx() < end && buffer.cur(0) &&
                   unicode::char_ext::is_variation_selector(buffer.cur(0)->glyph_id)) {
                next_char(buffer, buffer.cur(0)->glyph_id);
            }
        } else {
            next_char(buffer, buffer.cur(0)->glyph_id);
        }
    }

    if (buffer.idx() < end && buffer.cur(0)) {
        next_char(buffer, buffer.cur(0)->glyph_id);
    }
    return true;
}

/// Port of `decompose_multi_char_cluster`.
void decompose_multi_char_cluster(const NormalizeContext& ctx, size_t end,
                                  bool short_circuit) {
    Buffer& buffer = *ctx.buffer;
    size_t i = buffer.idx();
    while (i < end && buffer.allocation_successful()) {
        if (i < buffer.glyph_infos().size() &&
            unicode::char_ext::is_variation_selector(buffer.glyph_infos()[i].glyph_id)) {
            handle_variation_selector_cluster(ctx, end);
            return;
        }
        i += 1;
    }

    while (buffer.idx() < end && buffer.allocation_successful()) {
        decompose_current_character(ctx, short_circuit);
    }
}

/// Port of `compare_combining_class`: a stable "should move after" predicate.
bool compare_combining_class(const GlyphInfo& a, const GlyphInfo& b) {
    return a.modified_combining_class() > b.modified_combining_class();
}

} // namespace

std::optional<std::pair<uint32_t, uint32_t>> decompose_unicode(const NormalizeContext& /*ctx*/,
                                                               uint32_t ab) {
    const auto decomposed = unicode::decompose(ab);
    if (!decomposed.has_value()) return std::nullopt;
    if (!decomposed->is_pair) return std::make_pair(decomposed->value, 0u);
    return std::make_pair(decomposed->value, decomposed->second);
}

std::optional<uint32_t> compose_unicode(const NormalizeContext& /*ctx*/, uint32_t a, uint32_t b) {
    return unicode::compose(a, b);
}

std::optional<bool> normalize(const ShapePlan& plan, Buffer& buffer, const ShaperFont& font) {
    if (buffer.is_empty()) return true;

    NormalizationMode mode = plan.shaper->normalization_preference;
    if (mode == NormalizationMode::Auto) {
        // Both arms upstream end up at ComposedDiacritics; the distinction is
        // kept because a comment there records the alternative that was tried.
        (void)plan.has_gpos_mark;
        mode = NormalizationMode::ComposedDiacritics;
    }

    NormalizeContext ctx;
    ctx.plan = &plan;
    ctx.buffer = &buffer;
    ctx.font = &font;
    ctx.decompose = plan.shaper->decompose != nullptr ? plan.shaper->decompose : decompose_unicode;
    ctx.compose = plan.shaper->compose != nullptr ? plan.shaper->compose : compose_unicode;

    const bool always_short_circuit = mode == NormalizationMode::None;
    const bool might_short_circuit =
        always_short_circuit ||
        (mode != NormalizationMode::Decomposed &&
         mode != NormalizationMode::ComposedDiacriticsNoShortCircuit);

    // First round: decompose.
    bool all_simple = true;
    buffer.clear_output();
    {
        const size_t count = buffer.len();
        buffer.set_idx(0);
        while (true) {
            size_t end = buffer.idx() + 1;
            while (end < count && end < buffer.glyph_infos().size() &&
                   !buffer.glyph_infos()[end].is_unicode_mark()) {
                end += 1;
            }

            // Leave one base for the marks to cluster with.
            if (end < count) end -= 1;

            // From idx to end are simple clusters.
            if (might_short_circuit) {
                // Port of `font.nominal_glyphs(NominalGlyphs::new(infos))`: map
                // the glyphs that the font covers, *writing the result into
                // `normalizer_glyph_index`*, and stop at the first it lacks.
                // `map_glyphs_fast` later copies that field into `glyph_id`, so
                // counting without writing would map every glyph to 0.
                auto& infos = buffer.glyph_infos_mut();
                const size_t idx = buffer.idx();
                size_t done = 0;
                while (idx + done < end && idx + done < infos.size()) {
                    const auto glyph = font.nominal_glyph(infos[idx + done].glyph_id);
                    if (!glyph.has_value()) break;
                    infos[idx + done].set_normalizer_glyph_index(*glyph);
                    ++done;
                }
                buffer.next_glyphs(done);
            }

            while (buffer.idx() < end && buffer.allocation_successful()) {
                if (!decompose_current_character(ctx, might_short_circuit)) {
                    buffer.index_failed();
                }
            }

            if (buffer.idx() == count || !buffer.allocation_successful()) break;

            all_simple = false;

            // Find all the marks now.
            end = buffer.idx() + 1;
            while (end < count && end < buffer.glyph_infos().size() &&
                   buffer.glyph_infos()[end].is_unicode_mark()) {
                end += 1;
            }

            // idx to end is one non-simple cluster.
            decompose_multi_char_cluster(ctx, end, always_short_circuit);

            if (buffer.idx() >= count || !buffer.allocation_successful()) break;
        }

        // Decomposition can introduce marks into otherwise simple input.
        if (buffer.allocation_successful() && buffer.out_len() != count) all_simple = false;
        buffer.sync();
    }

    // Second round: reorder, in place.
    if (!all_simple) {
        const size_t count = buffer.len();
        size_t i = 0;
        while (i < count) {
            if (i >= buffer.glyph_infos().size() ||
                buffer.glyph_infos()[i].modified_combining_class() == 0) {
                i += 1;
                continue;
            }

            size_t end = i + 1;
            while (end < count && end < buffer.glyph_infos().size() &&
                   buffer.glyph_infos()[end].modified_combining_class() != 0) {
                end += 1;
            }

            // O(n^2), so only for a short sequence.
            if (end - i <= MAX_COMBINING_MARKS) {
                buffer.sort(i, end, compare_combining_class);
                if (plan.shaper->reorder_marks != nullptr) {
                    plan.shaper->reorder_marks(buffer, i, end);
                }
            }

            i = end + 1;
        }
    }

    if ((buffer.scratch_flags() & Buffer::SCRATCH_FLAG_HAS_CGJ) != 0) {
        // For all CGJ, check whether it prevented any reordering at all. If it
        // did not, make it skippable. https://github.com/harfbuzz/harfbuzz/issues/554
        auto& infos = buffer.glyph_infos_mut();
        for (size_t i = 1; i + 1 < infos.size(); ++i) {
            if (infos[i].glyph_id == 0x034F /* CGJ */) {
                const uint8_t last = infos[i - 1].modified_combining_class();
                const uint8_t next = infos[i + 1].modified_combining_class();
                if (next == 0 || last <= next) infos[i].unhide();
            }
        }
    }

    // Third round: recompose.
    if (!all_simple && buffer.allocation_successful() &&
        (mode == NormalizationMode::ComposedDiacritics ||
         mode == NormalizationMode::ComposedDiacriticsNoShortCircuit)) {
        // As upstream notes, ccc=0 characters are never combined with their
        // previous starter.
        const size_t count = buffer.len();
        size_t starter = 0;
        buffer.clear_output();
        buffer.next_glyph();
        while (buffer.idx() < count && buffer.allocation_successful()) {
            const GlyphInfo* cur = buffer.cur(0);
            if (!cur) break;

            // A non-mark is never composed with its preceding starter: both an
            // optimisation and a feature for Hangul, whose fonts do not mix
            // precomposed syllables with jamo.
            const auto prev = buffer.prev();
            const bool composable =
                cur->is_unicode_mark() &&
                (starter == buffer.out_len() - 1 ||
                 (prev.has_value() && prev->modified_combining_class() <
                                          cur->modified_combining_class()));
            if (composable) {
                const auto& out = buffer.out_info();
                std::optional<uint32_t> composed;
                if (starter < out.size()) {
                    composed = ctx.compose(ctx, out[starter].glyph_id, cur->glyph_id);
                }
                if (composed.has_value()) {
                    if (const auto glyph_id = ctx.nominal_glyph(*composed);
                        glyph_id.has_value()) {
                        // Copy to the out-buffer.
                        buffer.next_glyph();
                        if (!buffer.allocation_successful()) return true;

                        // Merge and remove the second composable.
                        buffer.merge_out_clusters(starter, buffer.out_len());
                        buffer.shrink_out_len(1);
                        // (the `-= 1` above)

                        // Modify the starter and carry on.
                        if (starter < buffer.out_info_mut().size()) {
                            GlyphInfo& info = buffer.out_info_mut()[starter];
                            info.glyph_id = *composed;
                            info.set_normalizer_glyph_index(*glyph_id);
                        }
                        buffer.set_idx(buffer.idx());
                        continue;
                    }
                }
            }

            // Blocked, or does not compose.
            buffer.next_glyph();

            const auto prev_now = buffer.prev();
            if (prev_now.has_value() && prev_now->modified_combining_class() == 0) {
                starter = buffer.out_len() - 1;
            }
        }

        buffer.sync();
    }

    return true;
}

} // namespace harfrust::normalize
