// Port of unicode-bidi-0.3.18/src/explicit.rs

#include "explicit.hpp"

namespace unicode_bidi {

namespace {

/// Port of `Status`: one entry of the directional status stack.
struct Status {
    Level level;
    /// Port of `OverrideStatus`.
    enum class Override { Neutral, Rtl, Ltr, Isolate } status = Override::Neutral;
};

/// Port of `char_data::is_rtl` (`RLE | RLO | RLI`).
constexpr bool class_is_rtl(BidiClass c) {
    return c == BidiClass::RLE || c == BidiClass::RLO || c == BidiClass::RLI;
}

} // namespace

void explicit_compute(const std::vector<uint8_t>& char_lengths,
                      const std::vector<BidiClass>& original_classes, Level para_level,
                      std::vector<Level>& levels, std::vector<BidiClass>& processing_classes,
                      LevelRunVec& runs) {
    std::vector<Status> stack;
    stack.push_back(Status{para_level, Status::Override::Neutral});

    uint32_t overflow_isolate_count = 0;
    uint32_t overflow_embedding_count = 0;
    uint32_t valid_isolate_count = 0;

    Level current_run_level = Level::ltr();
    size_t current_run_start = 0;

    for (size_t i = 0; i < original_classes.size(); ++i) {
        // `char_lengths[i]` is the byte length of the character starting at `i`,
        // or 0 for a continuation byte. Continuation bytes are written by the
        // copy loop of the character they belong to, so they carry no work of
        // their own (the crate visits the paragraph as `indices_lengths`, which
        // yields only character starts).
        const uint8_t len = char_lengths[i];
        if (len == 0) continue;
        const Status last = stack.back();

        switch (original_classes[i]) {
            // Rules X2-X5c.
            case BidiClass::RLE:
            case BidiClass::LRE:
            case BidiClass::RLO:
            case BidiClass::LRO:
            case BidiClass::RLI:
            case BidiClass::LRI:
            case BidiClass::FSI: {
                // Retaining explicit formatting characters: the initiator keeps
                // the current level.
                levels[i] = last.level;

                // X5a-X5c.
                const bool is_isolate = original_classes[i] == BidiClass::RLI ||
                                        original_classes[i] == BidiClass::LRI ||
                                        original_classes[i] == BidiClass::FSI;
                if (is_isolate) {
                    if (last.status == Status::Override::Rtl) {
                        processing_classes[i] = BidiClass::R;
                    } else if (last.status == Status::Override::Ltr) {
                        processing_classes[i] = BidiClass::L;
                    }
                }

                Level new_level;
                bool ok = class_is_rtl(original_classes[i])
                              ? last.level.new_explicit_next_rtl(new_level)
                              : last.level.new_explicit_next_ltr(new_level);

                if (ok && overflow_isolate_count == 0 && overflow_embedding_count == 0) {
                    Status::Override override_status = Status::Override::Neutral;
                    switch (original_classes[i]) {
                        case BidiClass::RLO: override_status = Status::Override::Rtl; break;
                        case BidiClass::LRO: override_status = Status::Override::Ltr; break;
                        case BidiClass::RLI:
                        case BidiClass::LRI:
                        case BidiClass::FSI: override_status = Status::Override::Isolate; break;
                        default: break;
                    }
                    stack.push_back(Status{new_level, override_status});
                    if (is_isolate) {
                        valid_isolate_count += 1;
                    } else {
                        // The spec does not spell this out, but every reference
                        levels[i] = new_level;
                    }
                } else if (is_isolate) {
                    overflow_isolate_count += 1;
                } else if (overflow_isolate_count == 0) {
                    overflow_embedding_count += 1;
                }

                if (!is_isolate) {
                    // X9.
                    processing_classes[i] = BidiClass::BN;
                }
                break;
            }

            // X6a.
            case BidiClass::PDI: {
                if (overflow_isolate_count > 0) {
                    overflow_isolate_count -= 1;
                } else if (valid_isolate_count > 0) {
                    overflow_embedding_count = 0;
                    while (!stack.empty()) {
                        const Status popped = stack.back();
                        stack.pop_back();
                        if (popped.status == Status::Override::Isolate) break;
                    }
                    valid_isolate_count -= 1;
                }

                const Status now = stack.back();
                levels[i] = now.level;
                if (now.status == Status::Override::Rtl) {
                    processing_classes[i] = BidiClass::R;
                } else if (now.status == Status::Override::Ltr) {
                    processing_classes[i] = BidiClass::L;
                }
                break;
            }

            // X7.
            case BidiClass::PDF: {
                if (overflow_isolate_count > 0) {
                    // Do nothing.
                } else if (overflow_embedding_count > 0) {
                    overflow_embedding_count -= 1;
                } else if (last.status != Status::Override::Isolate && stack.size() >= 2) {
                    stack.pop_back();
                }
                levels[i] = stack.back().level;
                // X9 part of retaining explicit formatting characters.
                processing_classes[i] = BidiClass::BN;
                break;
            }

            // Nothing.
            case BidiClass::B:
                break;

            // X6.
            default: {
                levels[i] = last.level;
                // Not in the spec, but the reference behaviour (L2/23-014).
                if (original_classes[i] != BidiClass::BN) {
                    if (last.status == Status::Override::Rtl) {
                        processing_classes[i] = BidiClass::R;
                    } else if (last.status == Status::Override::Ltr) {
                        processing_classes[i] = BidiClass::L;
                    }
                }
                break;
            }
        }

        // Multi-byte characters repeat their result on every byte.
        for (uint8_t j = 1; j < len; ++j) {
            levels[i + j] = levels[i];
            processing_classes[i + j] = processing_classes[i];
        }

        // Identify level runs for `prepare::isolating_run_sequences`.
        if (i == 0) {
            current_run_level = levels[i];
        } else if (not_removed_by_x9(original_classes[i]) && levels[i] != current_run_level) {
            // BD7: end the last run and start a new one.
            runs.emplace_back(current_run_start, i);
            current_run_level = levels[i];
            current_run_start = i;
        }
    }

    // Append the trailing level run, if non-empty.
    if (levels.size() > current_run_start) {
        runs.emplace_back(current_run_start, levels.size());
    }
}

} // namespace unicode_bidi
