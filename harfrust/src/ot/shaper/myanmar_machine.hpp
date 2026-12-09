// Port of harfrust-0.16.1/src/ot/shaper/myanmar_machine.rs (declarations).

#pragma once

#include <cstdint>

#include "buffer.hpp"

namespace harfrust::ot::myanmar_machine {

/// Port of `SyllableType` (Myanmar's).
enum class SyllableType : uint8_t {
    ConsonantSyllable = 0,
    PunctuationCluster = 1,
    BrokenCluster = 2,
    NonMyanmarCluster = 3,
};

/// Port of `find_syllables_myanmar`.
void find_syllables_myanmar(harfrust::Buffer& buffer);

} // namespace harfrust::ot::myanmar_machine
