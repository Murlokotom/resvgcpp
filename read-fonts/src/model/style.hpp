// Port of read-fonts-0.47.0/src/model/metrics/style.rs (the `sfnt` path).

#pragma once

#include <optional>
#include <utility>

#include "fixed.hpp"
#include "types.hpp"

namespace read_fonts {
class FontRef;
} // namespace read_fonts

namespace read_fonts::model {

/// Port of `ScriptMetrics<T>`.
template <typename T = font_types::F48Dot16>
struct ScriptMetrics {
    T x_size{};
    T y_size{};
    T x_offset{};
    T y_offset{};
};

/// Port of `Decoration<T>`: `position` is the baseline-to-top distance.
template <typename T = font_types::F48Dot16>
struct Decoration {
    T position{};
    T thickness{};
};

/// Port of `StyleMetrics`.
struct StyleMetrics {
    /// Design units per em, the unit of every measurement here.
    uint16_t units_per_em = 0;
    std::optional<ScriptMetrics<font_types::F48Dot16>> subscript;
    std::optional<ScriptMetrics<font_types::F48Dot16>> superscript;
    std::optional<Decoration<font_types::F48Dot16>> underline;
    std::optional<Decoration<font_types::F48Dot16>> strike_through;
    /// Italic angle in degrees; not a length.
    std::optional<font_types::Fixed> italic_angle;
    /// Whether `post` reports a fixed pitch.
    std::optional<bool> is_fixed_pitch;

    /// Port of `StyleMetrics::from_sfnt` at an empty location (no `MVAR`).
    static StyleMetrics from_sfnt(const FontRef& tables);
};

} // namespace read_fonts::model
