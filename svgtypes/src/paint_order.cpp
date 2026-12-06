// Port of svgtypes/src/paint_order.rs

#include "paint_order.hpp"
#include "stream.hpp"
#include <algorithm>

namespace svgtypes {

PaintOrder PaintOrder::from_str(std::string_view text) {
    PaintOrder result; // default

    std::array<PaintOrderKind, 3> order = {PaintOrderKind::Fill, PaintOrderKind::Stroke, PaintOrderKind::Markers};

    Stream s(text);
    size_t count = 0;
    while (!s.at_end() && count < 3) {
        s.skip_spaces();
        auto name = s.consume_ascii_ident();
        s.skip_spaces();
        PaintOrderKind kind;
        if (name == "normal") return PaintOrder{};
        else if (name == "fill") kind = PaintOrderKind::Fill;
        else if (name == "stroke") kind = PaintOrderKind::Stroke;
        else if (name == "markers") kind = PaintOrderKind::Markers;
        else return PaintOrder{};

        // find index of kind in order[count..]
        auto it = std::find(order.begin() + count, order.end(), kind);
        if (it == order.end()) return PaintOrder{};
        size_t index = (size_t)(it - (order.begin() + count));
        // rotate_right by 1 on order[count ..= count+index]
        std::rotate(order.begin() + count, order.begin() + count + index, order.begin() + count + index + 1);
        count += 1;
    }

    s.skip_spaces();
    if (!s.at_end()) {
        // Any trailing data is an error.
        return PaintOrder{};
    }

    result.order = order;
    return result;
}

} // namespace svgtypes
