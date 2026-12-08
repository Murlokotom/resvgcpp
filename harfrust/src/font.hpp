// Port of `harfrust::Font`, the input side of `ShaperFont::new`.
//
// Upstream `Font` is an owned `skrifa::Font`; the port carries the SFNT bytes
// and the face index, which is what `ShaperFont` reads them from anyway. This
// is the type the `lib.hpp` interface (`RESVGCPP_HARFRUST=PORTED`) exposes, so
// `usvg` can build one without knowing which backend it links.

#pragma once

#include <cstdint>
#include <vector>

namespace harfrust {

/// Port of `harfrust::Font`, as the interface spells it.
struct Font {
    /// The SFNT bytes. Must outlive any `ShaperFont` built from it.
    const std::vector<uint8_t>* data = nullptr;
    /// The face index within a collection.
    uint32_t index = 0;
};

} // namespace harfrust
