// Port of harfrust-0.16.1/src/ot/shaper/khmer_machine.rs (declarations).

#pragma once

#include "buffer.hpp"

namespace harfrust::ot::khmer_machine {

/// Port of `SyllableType` (Khmer's, which differs from Indic's).
enum class SyllableType : uint8_t {
    ConsonantSyllable = 0,
    BrokenCluster = 1,
    NonKhmerCluster = 2,
};

/// Port of `find_syllables_khmer`.
void find_syllables_khmer(harfrust::Buffer& buffer);

} // namespace harfrust::ot::khmer_machine
