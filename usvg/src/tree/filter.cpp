// Port of usvg/src/tree/filter.rs

#include "filter.hpp"

namespace usvg {

tiny_skia_path::NonZeroRect Filter::rect() const {
    auto region = filter->region;
    return *tiny_skia_path::NonZeroRect::from_xywh(region.x, region.y, region.width, region.height);
}

} // namespace usvg
