// Port of unicode-bidi-0.3.18/src/implicit.rs
//
// "3.3.4 Resolving Weak Types" (W1-W7), "3.3.5 Resolving Neutral Types" (N0-N2,
// including the bracket-pair pass of BD16) and "3.3.6 Resolving Implicit Levels".
#pragma once

#include <cstdint>
#include <vector>

#include "level.hpp"
#include "prepare.hpp"

namespace unicode_bidi {

/// Port of `implicit::resolve_weak`.
void resolve_weak(const std::vector<uint8_t>& char_lengths, const IsolatingRunSequence& sequence,
                  std::vector<BidiClass>& processing_classes);

/// Port of `implicit::resolve_neutral`.
void resolve_neutral(const std::vector<uint8_t>& char_lengths,
                     const std::vector<size_t>& char_starts, const IsolatingRunSequence& sequence,
                     const std::vector<Level>& levels,
                     const std::vector<BidiClass>& original_classes,
                     std::vector<BidiClass>& processing_classes);

/// Port of `implicit::resolve_levels`. Returns the maximum level reached.
Level resolve_levels(const std::vector<BidiClass>& processing_classes,
                     std::vector<Level>& levels);

} // namespace unicode_bidi
