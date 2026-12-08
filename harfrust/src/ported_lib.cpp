// The `lib.hpp` interface backed by the in-tree port instead of HarfBuzz.
//
// `RESVGCPP_HARFRUST=HARFBUZZ` links `src/lib.cpp` (the HarfBuzz shim);
// `PORTED` links this file instead. Both implement the same `harfrust::`
// declarations in `lib.hpp`, so a consumer cannot tell which it got — which is
// the point of the switch.
//
// The port has richer types than the interface needs (`harfrust::Tag` is a
// struct, the buffer's `script()` returns a `Script`), so this file converts at
// the boundary and nowhere else. Everything below the boundary is the real
// port: `planner.cpp`, `shape.cpp`, the shapers and the lookup engine.

#include "lib.hpp"

#include <cstring>
#include <span>
#include <vector>

#include "buffer.hpp"
#include "feature.hpp"
#include "language.hpp"
#include "plan.hpp"
#include "script.hpp"
#include "shape.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

namespace harfrust {

namespace {

/// `harfrust::Tag` (the port's struct) from the interface's `uint32_t`.
Tag to_port_tag(Tag interface) { return Tag{interface}; }

/// The port's `Feature` from the interface's.
port_feature_tag_unused_placeholder_dummy() {}

} // namespace

} // namespace harfrust
