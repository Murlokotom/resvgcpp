// Port of filtra/src/lib.rs (implementation parts declared in transform.hpp).

#include "transform.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace filtra {

IntRect Transform::covered_pixels(const types::Rect& rect) const {
    if (!(rect.width > 0.0f && rect.height > 0.0f && std::fabs(sx) > 0.0f && std::fabs(sy) > 0.0f)) {
        return IntRect{};
    }

    const std::array<float, 2> xs = {rect.x * sx + tx, (rect.x + rect.width) * sx + tx};
    const std::array<float, 2> ys = {rect.y * sy + ty, (rect.y + rect.height) * sy + ty};

    const float x0 = std::min(xs[0], xs[1]);
    const float x1 = std::max(xs[0], xs[1]);
    const float y0 = std::min(ys[0], ys[1]);
    const float y1 = std::max(ys[0], ys[1]);

    return IntRect::new_(static_cast<int32_t>(std::floor(x0)), static_cast<int32_t>(std::floor(y0)),
                         static_cast<int32_t>(std::ceil(x1)), static_cast<int32_t>(std::ceil(y1)));
}

} // namespace filtra
