// Port of harfrust-0.16.1/src/ot/shaper/khmer.rs (declarations).

#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "ot/map.hpp"

namespace harfrust {
struct ShapePlan;
}

namespace harfrust::ot {

/// Port of `KhmerShapePlan`: one mask per `KHMER_FEATURES` entry.
struct KhmerShapePlan {
    std::array<Mask, 9> mask_array{};
};

/// Port of `KhmerShapePlan::new` behind `create_data`.
[[nodiscard]] std::shared_ptr<void> khmer_create_data(const ShapePlan& plan);

/// Port of `collect_features`.
void collect_features_khmer(void* planner);

/// Port of `override_features`.
void override_features_khmer(void* planner);

} // namespace harfrust::ot
