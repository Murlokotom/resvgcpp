// Port of harfrust-0.16.1/src/ot/shaper/indic_machine.rs (the declarations).
//
// One function: `find_syllables_indic` tags every glyph with the syllable it
// belongs to and what kind of syllable it is. The machine is a ragel output and
// its tables live in `indic_machine.cpp`.

#pragma once

#include "buffer.hpp"
#include "ot/shaper/indic.hpp"

namespace harfrust::ot {

/// Port of `find_syllables_indic`.
void find_syllables_indic(Buffer& buffer);

} // namespace harfrust::ot
