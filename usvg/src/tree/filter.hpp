// Port of usvg/src/tree/filter.rs

#pragma once

#include <memory>
#include <string>
#include "mod.hpp"
#include "../../../filtra_types/src/filter.hpp"

namespace usvg {

/// A filter element.
///
/// `filter` element in the SVG. It dereferences to its region and primitives in user space.
struct Filter {
    NonEmptyString id{""};
    std::shared_ptr<filtra_types::Filter<Group>> filter;

    /// Element's ID.
    const std::string& id_get() const { return id.get(); }

    /// Filter region. `x`, `y`, `width` and `height` in the SVG.
    tiny_skia_path::NonZeroRect rect() const;
};

} // namespace usvg
