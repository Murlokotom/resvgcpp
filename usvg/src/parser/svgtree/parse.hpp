#pragma once

#include "parser/svgtree/mod.hpp"
#include "roxmltree/src/lib.hpp"

namespace usvg::svgtree {

std::optional<Document> parse(roxmltree::Document& xml,
                              const std::optional<std::string>& injected_stylesheet,
                              uint32_t max_depth);

// Port of parse.rs find_circular_references: returns the (NodeId, AId) pairs
// whose reference closes a cycle; stored in Document::circular_references and
// consulted by Node::attribute/find_attribute.
std::vector<std::pair<uint32_t, AId>> find_circular_references(Document& doc);

} // namespace usvg::svgtree
