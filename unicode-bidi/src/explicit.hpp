// Port of unicode-bidi-0.3.18/src/explicit.rs
//
// "3.3.2 Explicit Levels and Directions" (UAX #9 X1-X8), plus level-run
// identification (BD7).
#pragma once

#include <vector>

#include "level.hpp"
#include "prepare.hpp"

namespace unicode_bidi {

/// Port of `explicit::compute`.
///
/// `processing_classes[i]` must hold the original class of the character at byte
/// `i` on entry; the function rewrites it in place. `levels` is resized by the
/// caller to the paragraph length and is likewise rewritten.
void explicit_compute(const std::vector<uint8_t>& char_lengths,
                      const std::vector<BidiClass>& original_classes, Level para_level,
                      std::vector<Level>& levels, std::vector<BidiClass>& processing_classes,
                      LevelRunVec& runs);

} // namespace unicode_bidi
