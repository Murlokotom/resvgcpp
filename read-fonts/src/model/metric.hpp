// Port of read-fonts-0.47.0/src/model/metrics.rs (the shared `metric` helper).
//
// At the font's default location there are no `MVAR` deltas, so `metric` is
// just `F48Dot16::from_i32`. The parameter is kept so call sites read like the
// Rust ones and so a varied location can be added without touching them.
#pragma once

#include <cstdint>

#include "fixed.hpp"

namespace read_fonts::model {

/// Port of `metric(value, deltas, tag)` with `deltas == None`.
inline font_types::F48Dot16 metric(int32_t value) {
    return font_types::F48Dot16::from_i32(value);
}

} // namespace read_fonts::model
