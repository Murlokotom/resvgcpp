// Port of unicode-bidi-0.3.18/src/prepare.rs

#include "prepare.hpp"

#include <algorithm>

namespace unicode_bidi {

std::vector<size_t> IsolatingRunSequence::forwards_from(size_t pos,
                                                        size_t level_run_index) const {
    std::vector<size_t> out;
    if (level_run_index >= runs.size()) return out;
    // `(pos..runs[0].end)` then every later run in full.
    for (size_t i = pos; i < runs[level_run_index].second; ++i) out.push_back(i);
    for (size_t r = level_run_index + 1; r < runs.size(); ++r) {
        for (size_t i = runs[r].first; i < runs[r].second; ++i) out.push_back(i);
    }
    return out;
}

std::vector<size_t> IsolatingRunSequence::backwards_from(size_t pos,
                                                         size_t level_run_index) const {
    std::vector<size_t> out;
    if (level_run_index >= runs.size()) return out;
    // `(current.start..pos).rev()` then earlier runs, each reversed.
    for (size_t i = pos; i-- > runs[level_run_index].first;) out.push_back(i);
    for (size_t r = level_run_index; r-- > 0;) {
        for (size_t i = runs[r].second; i-- > runs[r].first;) out.push_back(i);
    }
    return out;
}

void isolating_run_sequences(Level para_level, const std::vector<BidiClass>& original_classes,
                             const std::vector<Level>& levels, const LevelRunVec& runs,
                             bool has_isolate_controls,
                             std::vector<IsolatingRunSequence>& out) {
    if (!has_isolate_controls) {
        // BD13: without isolate initiators every level run is its own sequence.
        for (const auto& run : runs) {
            // `position(not_removed_by_x9)` over the run, then that index's level.
            size_t seq_index = 0;
            bool have_seq = false;
            for (size_t k = run.first; k < run.second; ++k) {
                if (not_removed_by_x9(original_classes[k])) {
                    seq_index = k;
                    have_seq = true;
                    break;
                }
            }
            const Level seq_level = levels[have_seq ? seq_index : run.first];

            // `rposition(not_removed_by_x9)`, falling back to the last element.
            size_t end_index = run.second - run.first - 1 + run.first;
            bool have_end = false;
            for (size_t k = run.second; k-- > run.first;) {
                if (not_removed_by_x9(original_classes[k])) {
                    end_index = k;
                    have_end = true;
                    break;
                }
            }
            const Level end_level = levels[have_end ? end_index : run.second - 1];

            // The last non-removed class before the run.
            Level pred_level = para_level;
            for (size_t k = run.first; k-- > 0;) {
                if (not_removed_by_x9(original_classes[k])) {
                    pred_level = levels[k];
                    break;
                }
            }
            // The next non-removed class after the run.
            Level succ_level = para_level;
            for (size_t k = run.second; k < original_classes.size(); ++k) {
                if (not_removed_by_x9(original_classes[k])) {
                    succ_level = levels[k];
                    break;
                }
            }

            IsolatingRunSequence seq;
            seq.runs.push_back(run);
            seq.sos = std::max(seq_level, pred_level).bidi_class();
            seq.eos = std::max(end_level, succ_level).bidi_class();
            out.push_back(std::move(seq));
        }
        return;
    }

    // With isolates, a sequence resumes after each isolate initiator's PDI.
    std::vector<std::vector<LevelRun>> stack;
    stack.emplace_back();
    std::vector<std::vector<LevelRun>> sequences;

    for (const auto& run : runs) {
        const BidiClass start_class = original_classes[run.first];
        // `end_class` skips BNs, falling back to `start_class`.
        BidiClass end_class = start_class;
        for (size_t k = run.second; k-- > run.first;) {
            if (not_removed_by_x9(original_classes[k])) {
                end_class = original_classes[k];
                break;
            }
        }

        std::vector<LevelRun> sequence;
        if (start_class == BidiClass::PDI && stack.size() > 1) {
            // Continue a sequence interrupted by an isolate.
            sequence = std::move(stack.back());
            stack.pop_back();
        }
        sequence.push_back(run);

        if (end_class == BidiClass::RLI || end_class == BidiClass::LRI ||
            end_class == BidiClass::FSI) {
            // Resume this sequence after the isolate.
            stack.push_back(std::move(sequence));
        } else {
            sequences.push_back(std::move(sequence));
        }
    }
    // Pop what is left, in reverse, skipping empties.
    for (size_t i = stack.size(); i-- > 0;) {
        if (!stack[i].empty()) sequences.push_back(std::move(stack[i]));
    }

    for (const auto& sequence : sequences) {
        if (sequence.empty()) continue;
        const size_t start_of_seq = sequence[0].first;
        const size_t runs_len = sequence.size();
        const size_t end_of_seq = sequence[runs_len - 1].second;

        IsolatingRunSequence result;
        result.runs = sequence;

        // `iter_forwards_from(start_of_seq, 0).find(not_removed_by_x9)`.
        size_t seq_index = start_of_seq;
        {
            auto it = result.forwards_from(start_of_seq, 0);
            for (size_t idx : it) {
                if (not_removed_by_x9(original_classes[idx])) {
                    seq_index = idx;
                    break;
                }
            }
        }
        const Level seq_level = levels[seq_index];

        // `iter_backwards_from(end_of_seq, runs_len - 1).find(..)`, falling back
        // to `end_of_seq - 1`.
        size_t end_index = end_of_seq - 1;
        {
            auto it = result.backwards_from(end_of_seq, runs_len - 1);
            for (size_t idx : it) {
                if (not_removed_by_x9(original_classes[idx])) {
                    end_index = idx;
                    break;
                }
            }
        }
        const Level end_level = levels[end_index];

        // The last non-removed class before the runs.
        Level pred_level = para_level;
        for (size_t k = start_of_seq; k-- > 0;) {
            if (not_removed_by_x9(original_classes[k])) {
                pred_level = levels[k];
                break;
            }
        }

        // The last non-removed class before `end_of_seq`, which decides whether an
        // isolate initiator ends the sequence.
        BidiClass last_non_removed = BidiClass::BN;
        for (size_t k = end_of_seq; k-- > 0;) {
            if (not_removed_by_x9(original_classes[k])) {
                last_non_removed = original_classes[k];
                break;
            }
        }

        Level succ_level = para_level;
        if (last_non_removed != BidiClass::RLI && last_non_removed != BidiClass::LRI &&
            last_non_removed != BidiClass::FSI) {
            for (size_t k = end_of_seq; k < original_classes.size(); ++k) {
                if (not_removed_by_x9(original_classes[k])) {
                    succ_level = levels[k];
                    break;
                }
            }
        }

        result.sos = std::max(seq_level, pred_level).bidi_class();
        result.eos = std::max(end_level, succ_level).bidi_class();
        out.push_back(std::move(result));
    }
}

} // namespace unicode_bidi
