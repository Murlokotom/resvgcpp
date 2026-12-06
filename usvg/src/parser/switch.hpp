// Port of resvg/crates/usvg/src/parser/switch.rs

#pragma once

#include "parser/converter.hpp"

namespace usvg::parser::switch_ {

using converter::Cache;
using converter::State;

// Port of switch.rs convert: converts a `switch` element by selecting the
// first child whose conditional-processing attributes pass.
void convert(svgtree::Node node, State& state, Cache& cache, Group& parent);

// Port of switch.rs is_condition_passed: checks requiredFeatures /
// requiredExtensions / systemLanguage.
bool is_condition_passed(svgtree::Node node, const Options& opt);

} // namespace usvg::parser::switch_
