// Port of usvg/src/tree/text.rs (behavioural parts).
//
// The type definitions live in `text.hpp` (mirroring the Rust file's single
// translation unit); this file holds the out-of-line methods.

#include "text.hpp"

#include <cstring>

namespace usvg {

bool FontVariation::operator==(const FontVariation& o) const {
    // Port of the manual `PartialEq`: compare the raw bits of `value`, so that
    // NaN == NaN and -0.0 != 0.0, exactly like Rust's `f32::to_bits`.
    uint32_t a = 0;
    uint32_t b = 0;
    std::memcpy(&a, &value, sizeof a);
    std::memcpy(&b, &o.value, sizeof b);
    return tag == o.tag && a == b;
}

void Text::subroots(std::vector<const Group*>& out) const {
    // Port of `Text::subroots`: only the flattened group is a subroot.
    if (flattened) out.push_back(flattened.get());
}

} // namespace usvg
