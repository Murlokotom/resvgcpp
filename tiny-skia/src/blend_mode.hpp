// Port of tiny-skia/src/blend_mode.rs

#pragma once

#include <optional>
#include "pipeline/mod.hpp"

namespace tiny_skia {

enum class BlendMode {
    Clear,
    Source,
    Destination,
    SourceOver,
    DestinationOver,
    SourceIn,
    DestinationIn,
    SourceOut,
    DestinationOut,
    SourceAtop,
    DestinationAtop,
    Xor,
    Plus,
    Modulate,
    Screen,
    Overlay,
    Darken,
    Lighten,
    ColorDodge,
    ColorBurn,
    HardLight,
    SoftLight,
    Difference,
    Exclusion,
    Multiply,
    Hue,
    Saturation,
    Color,
    Luminosity,
};

inline BlendMode BlendMode_default() { return BlendMode::SourceOver; }

bool BlendMode_should_pre_scale_coverage(BlendMode mode);
std::optional<pipeline::Stage> BlendMode_to_stage(BlendMode mode);

} // namespace tiny_skia
