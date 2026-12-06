// Port of usvg/src/parser/text.rs

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "parser/converter.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/text.hpp"

namespace usvg::parser::text {

// Port of `CharacterPosition`: the per-character `x`/`y`/`dx`/`dy` values
// collected from the `x`/`y`/`dx`/`dy` lists of the `text` and its `tspan`s.
struct CharacterPosition {
    std::optional<float> x;
    std::optional<float> y;
    std::optional<float> dx;
    std::optional<float> dy;
};

/// Port of `text.rs::convert`: builds the `Text` node from an SVG `text`
/// element and appends it to `parent`.
void convert(const svgtree::Node& text_node, converter::State& state, converter::Cache& cache,
             Group& parent);

// --- Helpers exposed for the equivalence harness -------------------------

/// Port of `conv_font_stretch`.
FontStretch conv_font_stretch(const svgtree::Node& node);

/// Port of `resolve_font_weight`.
float resolve_font_weight(const svgtree::Node& node);

/// Port of `count_chars`: the number of codepoints in the node's text
/// descendants.
size_t count_chars(const svgtree::Node& node);

/// Port of `resolve_rotate_list`.
std::vector<float> resolve_rotate_list(const svgtree::Node& text_node);

/// Port of `convert_writing_mode`.
WritingMode convert_writing_mode(const svgtree::Node& text_node);

/// Port of `resolve_positions_list`.
std::vector<CharacterPosition> resolve_positions_list(const svgtree::Node& text_node,
                                                      const converter::State& state);

/// Port of `parse_font_variation_settings`.
std::vector<FontVariation> parse_font_variation_settings(const svgtree::Node& node);

/// Port of `convert_font`.
Font convert_font(const svgtree::Node& node, const converter::State& state);

/// Port of `resolve_decoration`.
TextDecoration resolve_decoration(const svgtree::Node& tspan, const converter::State& state,
                                  converter::Cache& cache);

/// Port of `convert_baseline_shift`.
std::vector<BaselineShift> convert_baseline_shift(const svgtree::Node& node,
                                                  const converter::State& state);

/// Port of `resolve_text_flow`.
std::optional<TextFlow> resolve_text_flow(const svgtree::Node& node, converter::State& state,
                                          converter::Cache& cache);

} // namespace usvg::parser::text
