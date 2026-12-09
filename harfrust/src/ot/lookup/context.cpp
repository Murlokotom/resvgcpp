// Port of harfrust-0.16.1/src/ot/lookup/context.rs: the context rule parser and
// appliers.
//
// A context rule matches a sequence of glyphs (by id, by class, or by coverage)
// and then applies nested lookups at recorded positions, which is what drives
// `apply_lookup`.


#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

std::optional<ParsedRule> parse_rule(std::span<const uint8_t> data,
                                     const RuleLayout& layout, size_t width) {
    ParsedRule rule;
    rule.chained = layout.chained;

    auto read_values = [&](size_t at, size_t count, std::vector<uint32_t>& out) {
        if (count == 0) return true;
        if (at > data.size() || count > (data.size() - at) / width) return false;
        out.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            uint32_t value = 0;
            for (size_t b = 0; b < width; ++b) {
                value = (value << 8) | data[at + i * width + b];
            }
            out.push_back(value);
        }
        return true;
    };

    auto read_records = [&](size_t at, size_t count) {
        if (count == 0) return true;
        if (at > data.size() || count > (data.size() - at) / 4) return false;
        rule.records.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const size_t rec = at + i * 4;
            SequenceLookupRecord record;
            record.sequence_index = uint16_t((uint16_t(data[rec]) << 8) | data[rec + 1]);
            record.lookup_list_index =
                uint16_t((uint16_t(data[rec + 2]) << 8) | data[rec + 3]);
            rule.records.push_back(record);
        }
        return true;
    };

    if (!layout.chained) {
        const auto glyph_count = Uints::at(data, 0, 1, 2);
        const auto record_count = Uints::at(data, 2, 1, 2);
        if (!glyph_count.has_value() || !record_count.has_value()) return std::nullopt;
        const size_t gc = glyph_count->get(0).value();
        const size_t rc = record_count->get(0).value();
        const size_t input_count = gc > 0 ? gc - 1 : 0;
        if (!read_values(4, input_count, rule.input)) return std::nullopt;
        const size_t records_at = 4 + input_count * width;
        if (!read_records(records_at, rc)) return std::nullopt;
        return rule;
    }

    const auto backtrack_count = Uints::at(data, 0, 1, 2);
    if (!backtrack_count.has_value()) return std::nullopt;
    const size_t bc = backtrack_count->get(0).value();
    const size_t backtrack_end = 2 + bc * width;
    if (!read_values(2, bc, rule.backtrack)) return std::nullopt;

    const auto input_count = Uints::at(data, backtrack_end, 1, 2);
    if (!input_count.has_value()) return std::nullopt;
    const size_t ic = input_count->get(0).value();
    const size_t input_end = backtrack_end + 2 + (ic > 0 ? ic - 1 : 0) * width;
    if (!read_values(backtrack_end + 2, ic > 0 ? ic - 1 : 0, rule.input)) {
        return std::nullopt;
    }

    const auto lookahead_count = Uints::at(data, input_end, 1, 2);
    if (!lookahead_count.has_value()) return std::nullopt;
    const size_t lc = lookahead_count->get(0).value();
    const size_t lookahead_end = input_end + 2 + lc * width;
    if (!read_values(input_end + 2, lc, rule.lookahead)) return std::nullopt;

    const auto record_count = Uints::at(data, lookahead_end, 1, 2);
    if (!record_count.has_value()) return std::nullopt;
    if (!read_records(lookahead_end + 2, record_count->get(0).value())) {
        return std::nullopt;
    }
    return rule;
}

/// Port of `Rules::read`: a 16-bit count and the offsets to its rules, parsed.

void read_rule_sets(std::span<const uint8_t> data, size_t sets_count,
                    const RuleLayout& layout, size_t width, size_t sets_offsets_at,
                    std::vector<RuleSet>& out, Budget& budget) {
    // Port of `charge_rules`: pay for every set and rule unconditionally, so no
    // early exit can leave a retained rule uncharged. `charge_rules` walks and
    // charges; the parse below is that walk.
    if (!budget.work(sets_count)) return;
    out.clear();
    out.resize(sets_count);
    for (size_t set_index = 0; set_index < sets_count; ++set_index) {
        const auto set_offset =
            Uints::at(data, sets_offsets_at + set_index * layout.offset_width, 1,
                      layout.offset_width);
        if (!set_offset.has_value() || set_offset->get(0).value() == 0) continue;
        const size_t set_at = set_offset->get(0).value();
        if (set_at >= data.size()) continue;
        const auto set_data = data.subspan(set_at);
        const auto count = Uints::at(set_data, 0, 1, 2);
        if (!count.has_value()) continue;
        const size_t n = count->get(0).value();
        if (!budget.work(n)) return;
        for (size_t r = 0; r < n; ++r) {
            const auto rule_offset =
                Uints::at(set_data, 2 + r * layout.offset_width, 1, layout.offset_width);
            if (!rule_offset.has_value() || rule_offset->get(0).value() == 0) continue;
            const size_t rule_at = rule_offset->get(0).value();
            if (rule_at >= set_data.size()) continue;
            if (auto rule = parse_rule(set_data.subspan(rule_at), layout, width);
                rule.has_value()) {
                // Port of `ParsedRule::byte_len`: the counts, the value arrays
                // and the lookup records.
                const size_t counts = rule->chained ? 8 : 4;
                const size_t values =
                    (rule->backtrack.size() + rule->input.size() + rule->lookahead.size()) *
                    width;
                if (!budget.work(counts + values + rule->records.size() * 4)) return;
                out[set_index].rules.push_back(std::move(*rule));
            }
        }
    }
}

/// Reads the coverage list at `at`: a count and that many coverage offsets.

std::vector<Coverage> read_coverage_list(std::span<const uint8_t> data, size_t count_at) {
    std::vector<Coverage> out;
    const auto count = Uints::at(data, count_at, 1, 2);
    if (!count.has_value()) return out;
    const size_t n = count->get(0).value();
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const auto offset = Uints::at(data, count_at + 2 + i * 2, 1, 2);
        if (!offset.has_value()) break;
        const size_t at = offset->get(0).value();
        if (at == 0 || at >= data.size()) {
            out.emplace_back();
            continue;
        }
        out.push_back(Coverage::new_(data.subspan(at)));
    }
    return out;
}

/// Port of `ChainContext1` for a *plain* sequence context: format 1.

bool apply_parsed_rule(ApplyContext& ctx, const ParsedRule& rule, const MatchFn& input_fn,
                       const MatchFn& lookahead_fn, const MatchFn& backtrack_fn) {
    if (!ctx.buffer->allocation_successful()) return false;

    size_t end_index = ctx.buffer->idx();
    size_t match_end = 0;
    const auto matched = match_input(ctx, rule.input, &input_fn, match_end, nullptr);
    if (!matched.has_value() || !*matched) {
        if (rule.chained) {
            ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), end_index);
        }
        return false;
    }
    if (!rule.chained) {
        ctx.buffer->unsafe_to_break(ctx.buffer->idx(), match_end);
        apply_lookup(ctx, rule.input.size(), match_end,
                     std::span<const SequenceLookupRecord>(rule.records));
        return true;
    }
    end_index = match_end;
    if (!match_lookahead(ctx, rule.lookahead, &lookahead_fn, match_end, end_index)) {
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), end_index);
        return false;
    }
    size_t start_index = ctx.buffer->out_len();
    if (!match_backtrack(ctx, rule.backtrack, &backtrack_fn, start_index)) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(start_index, end_index);
        return false;
    }
    ctx.buffer->unsafe_to_break_from_outbuffer(start_index, end_index);
    apply_lookup(ctx, rule.input.size(), match_end,
                 std::span<const SequenceLookupRecord>(rule.records));
    return true;
}


bool CachedSubtable::apply_chain_rules(ApplyContext& ctx, uint32_t index) const {
    const ChainContextRules& chain_rules = payload_as<ChainContextRules>();
    if (index >= chain_rules.rule_sets.size()) return false;

    // The matchers compare a rule value against a glyph id, or against the
    // glyph's class when the subtable is class-based.
    MatchFn input_fn;
    MatchFn backtrack_fn;
    MatchFn lookahead_fn;
    if (chain_rules.uses_classes) {
        const ClassDef* input_class = &chain_rules.input_class;
        const ClassDef* back_class = &chain_rules.backtrack_class;
        const ClassDef* look_class = &chain_rules.lookahead_class;
        input_fn = [input_class](GlyphInfo& info, uint32_t value) {
            return input_class->get(info.glyph_id) == value;
        };
        backtrack_fn = [back_class](GlyphInfo& info, uint32_t value) {
            return back_class->get(info.glyph_id) == value;
        };
        lookahead_fn = [look_class](GlyphInfo& info, uint32_t value) {
            return look_class->get(info.glyph_id) == value;
        };
    } else {
        input_fn = match_glyph;
        backtrack_fn = match_glyph;
        lookahead_fn = match_glyph;
    }

    for (const ParsedRule& rule : chain_rules.rule_sets[index].rules) {
        if (apply_parsed_rule(ctx, rule, input_fn, lookahead_fn, backtrack_fn)) return true;
        if (!ctx.buffer->allocation_successful()) return false;
    }
    return false;
}


bool CachedSubtable::apply_chain_coverage(ApplyContext& ctx, uint32_t /*index*/) const {
    const ChainContextCoverage& chain_coverage = payload_as<ChainContextCoverage>();
    const auto& sub = chain_coverage;

    // The matcher looks the coverage up by the value, which here is the index
    // into the input/lookahead/backtrack coverage arrays.
    auto make_fn = [](const std::vector<Coverage>* coverages) {
        return MatchFn([coverages](GlyphInfo& info, uint32_t at) {
            if (at >= coverages->size()) return false;
            return (*coverages)[at].covers(info.glyph_id);
        });
    };

    std::vector<uint32_t> input_indices(sub.inputs.size());
    for (size_t i = 0; i < input_indices.size(); ++i) input_indices[i] = uint32_t(i);
    std::vector<uint32_t> look_indices(sub.lookahead.size());
    for (size_t i = 0; i < look_indices.size(); ++i) look_indices[i] = uint32_t(i);
    std::vector<uint32_t> back_indices(sub.backtrack.size());
    for (size_t i = 0; i < back_indices.size(); ++i) back_indices[i] = uint32_t(i);

    const MatchFn input_fn = make_fn(&sub.inputs);
    const MatchFn look_fn = make_fn(&sub.lookahead);
    const MatchFn back_fn = make_fn(&sub.backtrack);

    size_t end_index = ctx.buffer->idx();
    size_t match_end = 0;
    const auto input_matches =
        match_input(ctx, input_indices, &input_fn, match_end, nullptr);
    if (!input_matches.has_value()) return false;

    if (!sub.chained) {
        if (!*input_matches) {
            ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), match_end);
            return false;
        }
        ctx.buffer->unsafe_to_break(ctx.buffer->idx(), match_end);
        apply_lookup(ctx, sub.inputs.size(), match_end,
                     std::span<const SequenceLookupRecord>(sub.records));
        return true;
    }

    if (*input_matches) end_index = match_end;
    if (!(*input_matches &&
          match_lookahead(ctx, look_indices, &look_fn, match_end, end_index))) {
        ctx.buffer->unsafe_to_concat(ctx.buffer->idx(), end_index);
        return false;
    }
    size_t start_index = ctx.buffer->out_len();
    if (!match_backtrack(ctx, back_indices, &back_fn, start_index)) {
        ctx.buffer->unsafe_to_concat_from_outbuffer(start_index, end_index);
        return false;
    }
    ctx.buffer->unsafe_to_break_from_outbuffer(start_index, end_index);
    apply_lookup(ctx, sub.inputs.size(), match_end,
                 std::span<const SequenceLookupRecord>(sub.records));
    return true;
}


} // namespace harfrust::ot
