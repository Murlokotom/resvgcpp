// Port of harfrust-0.16.1/src/ot/shaper/use_machine.rs (declarations).

#pragma once

#include <cstddef>
#include <cstdint>

#include "buffer.hpp"

namespace harfrust::ot::use_machine {

/// Port of `SyllableType` (USE's).
enum class SyllableType : uint8_t {
    IndependentCluster = 0,
    ViramaTerminatedCluster,
    SakotTerminatedCluster,
    StandardCluster,
    NumberJoinerTerminatedCluster,
    NumeralCluster,
    SymbolCluster,
    HieroglyphCluster,
    BrokenCluster,
    NonCluster,
};

/// Port of `included`: whether the scanner visits this glyph.
bool included(const GlyphInfo* infos, size_t i, const void* ctx);

/// Port of `not_ccs_default_ignorable`.
bool not_ccs_default_ignorable(const GlyphInfo& info);

/// Port of `find_syllables`.
void find_syllables(harfrust::Buffer& buffer);

} // namespace harfrust::ot::use_machine
