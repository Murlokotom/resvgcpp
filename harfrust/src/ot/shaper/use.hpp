// Port of harfrust-0.16.1/src/ot/shaper/use_.rs (declarations).

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "ot/map.hpp"

namespace harfrust {
struct ShapePlan;
class ShaperFont;
class Buffer;
} // namespace harfrust

namespace harfrust::normalize {
struct NormalizeContext;
} // namespace harfrust::normalize

namespace harfrust::ot {

/// Port of `UniversalShapePlan`.
struct UniversalShapePlan;

/// Port of `|plan| Box::new(UniversalShapePlan::new(plan))`.
[[nodiscard]] std::shared_ptr<void> use_create_data(const ShapePlan& plan);

/// Port of `collect_features`.
void collect_features_use(void* planner);

/// Port of `setup_masks`: first the Arabic joining masks when the script has
/// them, then the USE category of every glyph.
void setup_masks_use(const ShapePlan& plan, harfrust::Buffer& buffer);

/// Port of `preprocess_text`.
[[nodiscard]] bool preprocess_text_use(const ShapePlan& plan, const ShaperFont& font,
                                       harfrust::Buffer& buffer);

/// Port of `compose`: keep split matras apart.
[[nodiscard]] std::optional<uint32_t> compose_use(const normalize::NormalizeContext& ctx,
                                                  uint32_t a, uint32_t b);

} // namespace harfrust::ot
