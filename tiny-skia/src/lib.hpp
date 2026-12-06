// Port of tiny-skia/src/lib.rs (partial, foundational)

#pragma once

#include "../../tiny-skia-path/src/lib.hpp"
#include "../../tiny-skia-path/src/rect.hpp"
#include "../../tiny-skia-path/src/size.hpp"
#include "../../tiny-skia-path/src/transform.hpp"
#include "../../tiny-skia-path/src/path.hpp"
#include "../../tiny-skia-path/src/path_builder.hpp"
#include "../../tiny-skia-path/src/stroker.hpp"

namespace tiny_skia {

using tiny_skia_path::LengthU32;
using tiny_skia_path::IntRect;
using tiny_skia_path::IntSize;
using tiny_skia_path::Rect;
using tiny_skia_path::Size;
using tiny_skia_path::Point;
using tiny_skia_path::Transform;
using tiny_skia_path::Path;
using tiny_skia_path::PathBuilder;
using tiny_skia_path::PathSegment;
using tiny_skia_path::PathSegmentsIter;
using tiny_skia_path::PathStroker;
using tiny_skia_path::Stroke;
using tiny_skia_path::StrokeDash;
using tiny_skia_path::LineCap;
using tiny_skia_path::LineJoin;

} // namespace tiny_skia
