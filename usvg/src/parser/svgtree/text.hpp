#pragma once

#include "parser/svgtree/mod.hpp"
#include "simplecss/src/lib.hpp"

namespace usvg::svgtree {

// Port of text.rs parse_svg_text_element: parses the content of a <text>
// element into Text/Tspan/TextPath nodes with xml:space handling.
void parse_svg_text_element(const roxmltree::Node& parent, uint32_t parent_id,
                            const simplecss::StyleSheet& style_sheet, Document& doc);

} // namespace usvg::svgtree
