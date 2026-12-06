#pragma once

#include <functional>
#include <optional>
#include <unordered_map>

#include "parser/options.hpp"
#include "parser/svgtree/names.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/geom.hpp"
#include "tree/mod.hpp"

namespace usvg::text {
class FontCache;
} // namespace usvg::text

namespace usvg::parser::converter {

// Port of usvg parser/converter.rs State.
struct State {
    std::shared_ptr<svgtree::Node> parent_clip_path; // null = none
    bool inside_marker = false;
    // Stores the resolved fill and stroke of a use node or a path element (for markers)
    std::optional<std::pair<std::optional<Fill>, std::optional<Stroke>>> context_element;
    // The transform and bounding box of the path element whose markers are being converted.
    std::optional<std::pair<Transform, std::optional<NonZeroRect>>> context_path;
    bool fe_image_link = false;
    // A viewBox of the parent SVG element.
    NonZeroRect view_box = NonZeroRect::from_xywh(0.0f, 0.0f, 100.0f, 100.0f).value();
    // A size of the parent `use` element. Width and height can be set independently.
    std::pair<std::optional<float>, std::optional<float>> use_size;
    const Options* opt = nullptr;
};

// Port of usvg parser/converter.rs Cache.
// `usvg::Filter` is defined in tree/filter.hpp (forward-declared in tree/mod.hpp).
struct Cache {
    /// Port of the `fonts` field (`crate::text::cache::FontCache`).
    ///
    /// Held by pointer so this header does not have to pull in the whole font
    /// stack (`FontCache` needs `read-fonts`, which only the text TUs build
    /// against).
    std::shared_ptr<text::FontCache> fonts;

    /// Defined in converter.cpp, where `FontCache` is complete.
    Cache();

    std::unordered_map<std::string, std::shared_ptr<ClipPath>> clip_paths;
    std::unordered_map<std::string, std::shared_ptr<Mask>> masks;
    std::unordered_map<std::string, std::shared_ptr<usvg::Filter>> filters;
    std::unordered_map<std::string, Paint> paint;

    const svgtree::Document* svg_doc = nullptr;

    // used for ID generation
    size_t linear_gradient_index = 0;
    size_t radial_gradient_index = 0;
    size_t pattern_index = 0;
    size_t clip_path_index = 0;
    size_t text_path_index = 0;
    size_t mask_index = 0;
    size_t filter_index = 0;
    size_t image_index = 0;

    /// Port of `Cache::new(svg_doc, fontdb)`.
    static Cache new_(const svgtree::Document* svg_doc, std::shared_ptr<fontdb::Database> fontdb);

    // Generated IDs must not collide with the IDs of this document's elements.
    NonEmptyString gen_linear_gradient_id();
    NonEmptyString gen_radial_gradient_id();
    NonEmptyString gen_pattern_id();
    NonEmptyString gen_clip_path_id();
    NonEmptyString gen_text_path_id();
    NonEmptyString gen_mask_id();
    NonEmptyString gen_filter_id();
    NonEmptyString gen_image_id();
};

// Port of converter.rs convert_doc. On failure, `error_kind` (when provided)
// receives the usvg::Error kind; convert_doc returns Error::InvalidSize when
// the SVG doesn't have a valid size (converter.rs line 489).
std::optional<Tree> convert_doc(const svgtree::Document& doc, const Options& opt,
                                ErrorKind* error_kind = nullptr);

// Port of converter.rs convert_children (pub(crate) in Rust; also used by marker.cpp).
void convert_children(const svgtree::Node& parent_node, State& state, Cache& cache, Group& parent);

// Port of converter.rs SvgNode::is_visible_element (pub(crate) in Rust; exposed
// for text.cpp).
bool is_visible_element(const svgtree::Node& node, const Options& opt);

// Port of converter.rs SvgNode::try_convert_length (pub(crate) in Rust; exposed
// for text.cpp).
std::optional<float> try_convert_length(const svgtree::Node& node, svgtree::AId aid,
                                        Units object_units, const State& state);

// Port of converter.rs convert_clip_path_elements (pub(crate) in Rust).
void convert_clip_path_elements(const svgtree::Node& clip_node, State& state, Cache& cache,
                                Group& parent);

// Port of converter.rs SvgNode::resolve_transform (pub(crate) in Rust; a free
// function here as a C++ deviation).
tiny_skia_path::Transform resolve_transform(const svgtree::Node& node, svgtree::AId transform_aid,
                                            const State& state);

// Port of converter.rs convert_group with the Rust `collect_children` closure shape.
// The overrides closure runs right after group creation and before clip/mask
// resolution, mirroring the Rust callback contract.
std::shared_ptr<Group> convert_group_with_overrides(
    const svgtree::Node& node, const State& state, bool force, Cache& cache, Group& parent,
    const std::function<void(Group&)>& collect_children);

// Port of converter.rs convert_element_impl (pub(crate) helpers split in Rust).
// Exposed for use_node.cpp which converts `use` children through the same machinery.
void convert_element(const svgtree::Node& node, State& state, Cache& cache, Group& parent);

} // namespace usvg::parser::converter
