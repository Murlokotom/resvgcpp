// Port of harfrust-0.16.1/src/ot/shaper/vowel_constraints.rs (declaration).
//
// The table of vowel pairs is generated upstream by
// `gen-vowel-constraints.py`; the port transcribes the generated code in
// `vowel_constraints.cpp`, keeping the per-script lists in the same order.

#pragma once

#include "buffer.hpp"

namespace harfrust::ot {

/// Port of `preprocess_text_vowel_constraints`: insert a dotted circle between
/// two vowel signs that would reorder into a different vowel.
void preprocess_text_vowel_constraints(Buffer& buffer);

} // namespace harfrust::ot
