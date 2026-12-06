// Port of unicode-bidi-0.3.18/src/implicit.rs

#include "implicit.hpp"

#include <algorithm>
#include <optional>

#include "char_data.hpp"

namespace unicode_bidi {

namespace {

/// Port of `is_NI`: neutral or isolate formatting characters.
constexpr bool is_NI(BidiClass c) {
    return c == BidiClass::B || c == BidiClass::S || c == BidiClass::WS || c == BidiClass::ON ||
           c == BidiClass::FSI || c == BidiClass::LRI || c == BidiClass::RLI ||
           c == BidiClass::PDI;
}

/// Port of `BracketPair`.
struct BracketPair {
    size_t start = 0;
    size_t end = 0;
    size_t start_run = 0;
    size_t end_run = 0;
};

/// Port of `identify_bracket_pairs` (BD16).
void identify_bracket_pairs(const std::vector<uint8_t>& char_lengths,
                            const std::vector<size_t>& char_starts,
                            const IsolatingRunSequence& run_sequence,
                            const std::vector<BidiClass>& original_classes,
                            std::vector<BracketPair>& bracket_pairs) {
    struct StackEntry {
        uint32_t opening;
        size_t index;
        size_t run;
    };
    std::vector<StackEntry> stack;

    for (size_t run_index = 0; run_index < run_sequence.runs.size(); ++run_index) {
        const auto& level_run = run_sequence.runs[run_index];
        for (size_t actual_index = level_run.first; actual_index < level_run.second;
             ++actual_index) {
            // Iterate character starts only, like `char_indices`.
            if (char_lengths[actual_index] == 0) continue;

            // All bracket characters are ON.
            if (original_classes[actual_index] != BidiClass::ON) continue;

            char_data::BidiMatchedOpeningBracket matched;
            if (!char_data::bidi_matched_opening_bracket(char_starts[actual_index], matched)) {
                continue;
            }
            if (matched.is_open) {
                // BD16: no room in the stack ends the pass for this sequence.
                if (stack.size() >= 63) break;
                stack.push_back(StackEntry{matched.opening, actual_index, run_index});
            } else {
                // Search the stack from the top for the matching opening bracket.
                for (size_t k = stack.size(); k-- > 0;) {
                    if (stack[k].opening == matched.opening) {
                        bracket_pairs.push_back(
                            BracketPair{stack[k].index, actual_index, stack[k].run, run_index});
                        // Pop through the matched element inclusively.
                        stack.resize(k);
                        break;
                    }
                }
            }
        }
    }
    // Ascending by the opening bracket's position.
    std::stable_sort(bracket_pairs.begin(), bracket_pairs.end(),
                     [](const BracketPair& a, const BracketPair& b) { return a.start < b.start; });
}

} // namespace

void resolve_weak(const std::vector<uint8_t>& char_lengths, const IsolatingRunSequence& sequence,
                  std::vector<BidiClass>& processing_classes) {
    // The crate collapses the W passes into one iteration, keeping the state each
    // rule needs about previous classes. That structure is reproduced verbatim.
    BidiClass prev_class_before_w4 = sequence.sos;
    BidiClass prev_class_before_w5 = sequence.sos;
    BidiClass prev_class_before_w1 = sequence.sos;
    bool last_strong_is_al = false;
    std::vector<size_t> et_run_indices;  // W5
    std::vector<size_t> bn_run_indices;  // W5 + retaining explicit formatting chars

    for (size_t run_index = 0; run_index < sequence.runs.size(); ++run_index) {
        const auto& level_run = sequence.runs[run_index];
        for (size_t i = level_run.first; i < level_run.second; ++i) {
            if (processing_classes[i] == BidiClass::BN) {
                // BNs are not real characters; remember the run for W5.
                bn_run_indices.push_back(i);
                continue;
            }

            // The class as W2 saw it, before W1 could rewrite it.
            BidiClass w2_processing_class = processing_classes[i];

            // W1.
            if (processing_classes[i] == BidiClass::NSM) {
                switch (prev_class_before_w1) {
                    case BidiClass::RLI:
                    case BidiClass::LRI:
                    case BidiClass::FSI:
                    case BidiClass::PDI: processing_classes[i] = BidiClass::ON; break;
                    default: processing_classes[i] = prev_class_before_w1; break;
                }
                // W1 runs before W2, so W2 sees the rewritten class.
                w2_processing_class = processing_classes[i];
            }

            prev_class_before_w1 = processing_classes[i];

            // W2, W3.
            if (processing_classes[i] == BidiClass::EN) {
                // W2: an EN after an AL strong type becomes AN.
                if (last_strong_is_al) processing_classes[i] = BidiClass::AN;
            } else if (processing_classes[i] == BidiClass::AL) {
                // W3.
                processing_classes[i] = BidiClass::R;
            }

            // Update `last_strong_is_al` from the pre-W1 class.
            switch (w2_processing_class) {
                case BidiClass::L:
                case BidiClass::R: last_strong_is_al = false; break;
                case BidiClass::AL: last_strong_is_al = true; break;
                default: break;
            }

            const BidiClass class_before_w456 = processing_classes[i];

            // W4, W5, and the separator part of W6.
            if (processing_classes[i] == BidiClass::EN) {
                // W5: an ET run next to an EN becomes EN.
                for (size_t j : et_run_indices) processing_classes[j] = BidiClass::EN;
                et_run_indices.clear();
            } else if (processing_classes[i] == BidiClass::ES ||
                       processing_classes[i] == BidiClass::CS) {
                if (char_lengths[i] != 0) {
                    // The next class, skipping removed characters; `sos`/`eos`
                    // stand in at the sequence edges.
                    BidiClass next_class = sequence.eos;
                    for (size_t j : sequence.forwards_from(i + char_lengths[i], run_index)) {
                        if (not_removed_by_x9(processing_classes[j])) {
                            next_class = processing_classes[j];
                            break;
                        }
                    }
                    if (next_class == BidiClass::EN && last_strong_is_al) {
                        // Apply W2 to `next_class`; `last_strong_is_al` cannot
                        // change before that character is reached.
                        next_class = BidiClass::AN;
                    }
                    const BidiClass cls = processing_classes[i];
                    if ((prev_class_before_w4 == BidiClass::EN && cls == BidiClass::ES &&
                         next_class == BidiClass::EN) ||
                        (prev_class_before_w4 == BidiClass::EN && cls == BidiClass::CS &&
                         next_class == BidiClass::EN)) {
                        // W4.
                        processing_classes[i] = BidiClass::EN;
                    } else if (prev_class_before_w4 == BidiClass::AN && cls == BidiClass::CS &&
                               next_class == BidiClass::AN) {
                        // W4.
                        processing_classes[i] = BidiClass::AN;
                    } else {
                        // W6, separators only.
                        processing_classes[i] = BidiClass::ON;
                    }

                    // W6 plus the retained-formatting rule: when this became ON,
                    // adjacent BNs become ON too, before W5 can treat them as ET.
                    if (processing_classes[i] == BidiClass::ON) {
                        for (size_t idx : sequence.backwards_from(i, run_index)) {
                            if (processing_classes[idx] != BidiClass::BN) break;
                            processing_classes[idx] = BidiClass::ON;
                        }
                        for (size_t idx :
                             sequence.forwards_from(i + char_lengths[i], run_index)) {
                            if (processing_classes[idx] != BidiClass::BN) break;
                            processing_classes[idx] = BidiClass::ON;
                        }
                    }
                } else {
                    // A continuation byte repeats the answer of its start.
                    processing_classes[i] = processing_classes[i - 1];
                }
            } else if (processing_classes[i] == BidiClass::ET) {
                // W5: remember this ET for the next EN.
                if (prev_class_before_w5 == BidiClass::EN) {
                    processing_classes[i] = BidiClass::EN;
                } else {
                    // A BN run before this is now part of this ET run.
                    et_run_indices.insert(et_run_indices.end(), bn_run_indices.begin(),
                                          bn_run_indices.end());
                    et_run_indices.push_back(i);
                }
            }

            // Common loop tail.
            bn_run_indices.clear();
            // W6's separator branch does not affect what W5 cares about.
            prev_class_before_w5 = processing_classes[i];

            // W6, terminators only.
            if (prev_class_before_w5 != BidiClass::ET) {
                for (size_t j : et_run_indices) processing_classes[j] = BidiClass::ON;
                et_run_indices.clear();
            }

            prev_class_before_w4 = class_before_w456;
        }
    }
    // A trailing BN run never reaches the terminator branch above.
    for (size_t j : et_run_indices) processing_classes[j] = BidiClass::ON;
    et_run_indices.clear();

    // W7: an EN after an L strong type becomes L.
    bool last_strong_is_l = sequence.sos == BidiClass::L;
    for (const auto& run : sequence.runs) {
        for (size_t i = run.first; i < run.second; ++i) {
            switch (processing_classes[i]) {
                case BidiClass::EN:
                    if (last_strong_is_l) processing_classes[i] = BidiClass::L;
                    break;
                case BidiClass::L: last_strong_is_l = true; break;
                case BidiClass::R:
                case BidiClass::AL: last_strong_is_l = false; break;
                default: break;
            }
        }
    }
}

void resolve_neutral(const std::vector<uint8_t>& char_lengths,
                     const std::vector<size_t>& char_starts, const IsolatingRunSequence& sequence,
                     const std::vector<Level>& levels,
                     const std::vector<BidiClass>& original_classes,
                     std::vector<BidiClass>& processing_classes) {
    // `e` is the embedding direction.
    const BidiClass e = levels[sequence.runs[0].first].bidi_class();
    const BidiClass not_e = e == BidiClass::L ? BidiClass::R : BidiClass::L;

    // N0: process bracket pairs.
    std::vector<BracketPair> bracket_pairs;
    identify_bracket_pairs(char_lengths, char_starts, sequence, original_classes, bracket_pairs);

    for (const auto& pair : bracket_pairs) {
        bool found_e = false;
        bool found_not_e = false;
        std::optional<BidiClass> class_to_set;

        const uint8_t start_char_len = char_lengths[pair.start];
        // Iterate [pair.start, pair.end): the opening character is visited but
        // the closing one is not.
        for (size_t enclosed : sequence.forwards_from(pair.start + start_char_len,
                                                      pair.start_run)) {
            if (enclosed >= pair.end) break;
            const BidiClass cls = processing_classes[enclosed];
            if (cls == e) {
                found_e = true;
            } else if (cls == not_e) {
                found_not_e = true;
            } else if (cls == BidiClass::EN || cls == BidiClass::AN) {
                // Within this scope EN and AN count as R.
                if (e == BidiClass::L) {
                    found_not_e = true;
                } else {
                    found_e = true;
                }
            }
            if (found_e) break;
        }

        if (found_e) {
            class_to_set = e;
        } else if (found_not_e) {
            // Test for an established context before the opening bracket.
            BidiClass previous_strong = sequence.sos;
            for (size_t idx : sequence.backwards_from(pair.start, pair.start_run)) {
                const BidiClass cls = processing_classes[idx];
                if (cls == BidiClass::L || cls == BidiClass::R || cls == BidiClass::EN ||
                    cls == BidiClass::AN) {
                    previous_strong = cls;
                    break;
                }
            }
            // EN and AN count as R here.
            if (previous_strong == BidiClass::EN || previous_strong == BidiClass::AN) {
                previous_strong = BidiClass::R;
            }
            class_to_set = previous_strong;
        }

        if (class_to_set) {
            const BidiClass set = *class_to_set;
            const uint8_t end_char_len = char_lengths[pair.end];
            for (size_t k = pair.start; k < pair.start + start_char_len && k < processing_classes.size();
                 ++k) {
                processing_classes[k] = set;
            }
            for (size_t k = pair.end;
                 k < pair.end + end_char_len && k < processing_classes.size(); ++k) {
                processing_classes[k] = set;
            }
            // Retained BNs before the opening bracket follow it.
            for (size_t idx : sequence.backwards_from(pair.start, pair.start_run)) {
                if (processing_classes[idx] != BidiClass::BN) break;
                processing_classes[idx] = set;
            }
            // NSMs that originally followed a bracket take its new class.
            for (size_t idx : sequence.forwards_from(pair.start + start_char_len, pair.start_run)) {
                if (original_classes[idx] == BidiClass::NSM ||
                    processing_classes[idx] == BidiClass::BN) {
                    processing_classes[idx] = set;
                } else {
                    break;
                }
            }
            for (size_t idx : sequence.forwards_from(pair.end + end_char_len, pair.end_run)) {
                if (original_classes[idx] == BidiClass::NSM ||
                    processing_classes[idx] == BidiClass::BN) {
                    processing_classes[idx] = set;
                } else {
                    break;
                }
            }
        }
    }

    // N1 and N2: resolve runs of neutral-or-isolate characters.
    std::vector<size_t> indices;
    for (const auto& run : sequence.runs) {
        for (size_t i = run.first; i < run.second; ++i) indices.push_back(i);
    }

    BidiClass prev_class = sequence.sos;
    size_t pos = 0;
    while (pos < indices.size()) {
        size_t i = indices[pos];
        // BN counts here for the retained-formatting rule.
        if (!(is_NI(processing_classes[i]) || processing_classes[i] == BidiClass::BN)) {
            prev_class = processing_classes[i];
            ++pos;
            continue;
        }

        std::vector<size_t> ni_run;
        ni_run.push_back(i);
        BidiClass next_class = sequence.eos;
        ++pos;
        while (pos < indices.size()) {
            const size_t j = indices[pos];
            next_class = processing_classes[j];
            if (is_NI(next_class) || next_class == BidiClass::BN) {
                ni_run.push_back(j);
                ++pos;
            } else {
                break;
            }
        }
        if (pos >= indices.size()) next_class = sequence.eos;

        // N1, N2.
        BidiClass new_class;
        if (prev_class == BidiClass::L && next_class == BidiClass::L) {
            new_class = BidiClass::L;
        } else if ((prev_class == BidiClass::R &&
                    (next_class == BidiClass::R || next_class == BidiClass::AN ||
                     next_class == BidiClass::EN)) ||
                   (prev_class == BidiClass::AN &&
                    (next_class == BidiClass::R || next_class == BidiClass::AN ||
                     next_class == BidiClass::EN)) ||
                   (prev_class == BidiClass::EN &&
                    (next_class == BidiClass::R || next_class == BidiClass::AN ||
                     next_class == BidiClass::EN))) {
            new_class = BidiClass::R;
        } else {
            new_class = e;
        }
        for (size_t j : ni_run) processing_classes[j] = new_class;
        ni_run.clear();
        prev_class = processing_classes[i];
    }
}

Level resolve_levels(const std::vector<BidiClass>& processing_classes,
                     std::vector<Level>& levels) {
    Level max_level = Level::ltr();
    for (size_t i = 0; i < levels.size(); ++i) {
        const bool rtl = levels[i].is_rtl();
        const BidiClass cls = processing_classes[i];
        if (!rtl && (cls == BidiClass::AN || cls == BidiClass::EN)) {
            levels[i].raise(2);
        } else if ((!rtl && cls == BidiClass::R) || (rtl && cls == BidiClass::L) ||
                   (rtl && cls == BidiClass::EN) || (rtl && cls == BidiClass::AN)) {
            levels[i].raise(1);
        }
        if (levels[i] > max_level) max_level = levels[i];
    }
    return max_level;
}

} // namespace unicode_bidi
