// Port of harfrust-0.16.1/src/feature.rs

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "tag.hpp"

namespace harfrust {

/// An OpenType feature and the text range where it applies.
struct Feature {
    /// Start index for a feature that applies to the whole buffer.
    static constexpr uint32_t GLOBAL_START = 0;
    /// End index for a feature that applies to the whole buffer.
    static constexpr uint32_t GLOBAL_END = UINT32_MAX;

    Tag tag;
    uint32_t value = 1;
    uint32_t start = GLOBAL_START;
    uint32_t end = GLOBAL_END;

    /// Port of `Feature::new(tag, value, range)` for an unbounded range, which
    /// is the only form `usvg` builds.
    static constexpr Feature new_(Tag tag, uint32_t value = 1) {
        return Feature{tag, value, GLOBAL_START, GLOBAL_END};
    }

    /// Port of `Feature::new` with an explicit cluster range.
    static constexpr Feature with_range(Tag tag, uint32_t value, uint32_t start, uint32_t end) {
        return Feature{tag, value, start, end};
    }

    /// Port of `Feature::is_global`.
    [[nodiscard]] constexpr bool is_global() const {
        return start == GLOBAL_START && end == GLOBAL_END;
    }

    constexpr bool operator==(const Feature&) const = default;
};

/// Port of `FromStr for Feature`, i.e. HarfBuzz feature syntax:
///
///   - `kern` and `+kern` enable kerning globally,
///   - `-kern` and `kern=0` disable it globally,
///   - `aalt=2` selects value 2,
///   - `kern[5:]`, `kern[3:5]`, `kern[3]` limit the cluster range.
///
/// Returns `nullopt` where Rust returns `Err("invalid feature")`.
[[nodiscard]] std::optional<Feature> feature_from_str(std::string_view s);

} // namespace harfrust
