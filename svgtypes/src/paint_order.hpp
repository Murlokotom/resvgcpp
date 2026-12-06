// Port of svgtypes/src/paint_order.rs

#pragma once

#include <array>
#include <string_view>

namespace svgtypes {

enum class PaintOrderKind {
    Fill,
    Stroke,
    Markers,
};

struct PaintOrder {
    std::array<PaintOrderKind, 3> order = {PaintOrderKind::Fill, PaintOrderKind::Stroke, PaintOrderKind::Markers};

    static PaintOrder from_str(std::string_view text);
    bool operator==(const PaintOrder&) const = default;
};

} // namespace svgtypes
