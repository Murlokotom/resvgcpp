// Port of harfrust-0.16.1/src/ot/shaper/syllabic.rs (declarations).

#pragma once

#include <cstdint>
#include <optional>

#include "buffer.hpp"
#include "ot/layout.hpp"
#include "shaper_font.hpp"

namespace harfrust {
struct ShapePlan;
} // namespace harfrust

namespace harfrust::ot {

/// Port of `insert_dotted_circles`.
[[nodiscard]] std::optional<bool> insert_dotted_circles(
    const ShaperFont& font, Buffer& buffer, uint8_t broken_syllable_type,
    uint8_t dottedcircle_category, std::optional<uint8_t> repha_category,
    std::optional<uint8_t> dottedcircle_position);

/// Port of `record_syllable_cut`.
void record_syllable_cut(Buffer& buffer, size_t start, size_t end);

/// Port of `record_syllable_cut_slow`.
[[nodiscard]] bool record_syllable_cut_slow(Buffer& buffer, size_t start, size_t end);

/// Port of `syllabic_clear_var`.
std::optional<bool> syllabic_clear_var(const ShapePlan& plan, const ShaperFont& font,
                                       Buffer& buffer);

} // namespace harfrust::ot
