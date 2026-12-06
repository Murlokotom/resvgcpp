// Port of tiny-skia-path/src/dash.rs

#pragma once

#include <vector>
#include <optional>
#include "floating_point.hpp"

namespace tiny_skia_path {

struct Path;
struct PathBuilder;

struct StrokeDash {
    std::vector<float> array;
    float offset = 0.0f;
    NonZeroPositiveF32 interval_len = *NonZeroPositiveF32::new_(1.0f);
    float first_len = 0.0f;
    size_t first_index = 0;

    static std::optional<StrokeDash> new_(std::vector<float> dash_array, float dash_offset);
};

} // namespace tiny_skia_path
