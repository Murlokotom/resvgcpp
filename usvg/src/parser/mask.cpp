// Port of usvg/src/parser/mask.rs

#include "parser/mask.hpp"

#include "parser/paint_server.hpp"
#include "parser/svgtree/names.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/length.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::mask {

namespace {

// Port of converter.rs SvgNode::convert_length.
float node_convert_length(const svgtree::Node& node, svgtree::AId aid, usvg::Units units,
                          const converter::State& state, svgtypes::Length def) {
    svgtypes::Length length = def;
    if (auto a = node.attribute(aid)) {
        auto l = svgtypes::length_from_str(*a);
        if (l.is_ok()) length = l.unwrap();
    }
    return usvg::parser::units::convert_length(length, node, aid, units, state);
}

// FromValue for Units.
usvg::Units parse_units(std::string_view value, usvg::Units def) {
    if (value == "userSpaceOnUse") return usvg::Units::UserSpaceOnUse;
    if (value == "objectBoundingBox") return usvg::Units::ObjectBoundingBox;
    return def;
}

// FromValue for SvgNode (FuncIRI resolution).
svgtree::Node attribute_node(const svgtree::Node& node, svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return svgtree::Node();

    auto iri = svgtypes::FuncIRI::from_str(*v);
    if (!iri.is_ok()) return svgtree::Node();
    return node.document()->element_by_id(iri.unwrap().value);
}

} // namespace

// Port of mask.rs convert.
std::shared_ptr<Mask> convert(const svgtree::Node& node, const converter::State& state,
                              const std::function<std::optional<NonZeroRect>()>& object_bbox,
                              converter::Cache& cache) {
    // A `mask` attribute must reference a `mask` element.
    auto tag_name = node.tag_name();
    if (!tag_name || *tag_name != svgtree::EId::Mask) return nullptr;

    usvg::Units units = usvg::Units::ObjectBoundingBox;
    if (auto a = node.attribute(svgtree::AId::MaskUnits)) units = parse_units(*a, units);

    usvg::Units content_units = usvg::Units::UserSpaceOnUse;
    if (auto a = node.attribute(svgtree::AId::MaskContentUnits)) {
        content_units = parse_units(*a, content_units);
    }

    // Check if this element was already converted.
    //
    // Only `userSpaceOnUse` masks can be shared, because `objectBoundingBox` one
    // will be converted into user one and will become node-specific.
    bool cacheable = units == usvg::Units::UserSpaceOnUse &&
                     content_units == usvg::Units::UserSpaceOnUse;
    if (cacheable) {
        auto it = cache.masks.find(std::string(node.element_id()));
        if (it != cache.masks.end()) return it->second;
    }

    const svgtypes::Length minus10 = svgtypes::Length::new_(-10.0, svgtypes::LengthUnit::Percent);
    const svgtypes::Length p120 = svgtypes::Length::new_(120.0, svgtypes::LengthUnit::Percent);

    auto rect_opt = NonZeroRect::from_xywh(
        node_convert_length(node, svgtree::AId::X, units, state, minus10),
        node_convert_length(node, svgtree::AId::Y, units, state, minus10),
        node_convert_length(node, svgtree::AId::Width, units, state, p120),
        node_convert_length(node, svgtree::AId::Height, units, state, p120));
    if (!rect_opt) {
        // "Mask '{}' has an invalid size. Skipped."
        return nullptr;
    }
    NonZeroRect rect = *rect_opt;

    bool mask_all = false;
    if (units == usvg::Units::ObjectBoundingBox) {
        if (auto bbox = object_bbox()) {
            rect = rect.bbox_transform(*bbox);
        } else {
            // When mask units are `objectBoundingBox` and bbox is zero-sized - the
            // whole element should be masked.
            // Technically an UB, but this is what Chrome and Firefox do.
            mask_all = true;
        }
    }

    auto id_opt = NonEmptyString::new_(std::string(node.element_id()));
    if (!id_opt) return nullptr;
    NonEmptyString id = *id_opt;

    // Generate ID only when we're parsing `objectBoundingBox` mask for the second
    // time.
    if (!cacheable && cache.masks.count(id.get())) {
        id = cache.gen_mask_id();
    }
    const std::string id_copy = id.get();

    if (mask_all) {
        auto mask = std::make_shared<Mask>();
        mask->id = id;
        mask->rect = rect;
        mask->kind = MaskType::Luminance;
        mask->color_interpolation = ColorInterpolation::SRGB;
        mask->mask = nullptr;
        mask->root = std::make_shared<Group>();
        cache.masks[id_copy] = mask;
        return mask;
    }

    // Resolve linked mask.
    std::shared_ptr<Mask> mask;
    if (auto link = attribute_node(node, svgtree::AId::Mask); !link.is_null()) {
        mask = convert(link, state, object_bbox, cache);

        // Linked `mask` must be valid.
        if (!mask) return nullptr;
    }

    MaskType kind = MaskType::Luminance;
    if (auto k = node.attribute(svgtree::AId::MaskType); k && *k == "alpha") {
        kind = MaskType::Alpha;
    }

    auto out = std::make_shared<Mask>();
    out->id = id;
    out->rect = rect;
    out->kind = kind;
    out->color_interpolation = usvg::parser::paint_server::convert_color_interpolation(node);
    out->mask = mask;
    out->root = std::make_shared<Group>();

    // To emulate content `objectBoundingBox` units we have to put mask children
    // into a group with a transform.
    std::shared_ptr<Group> subroot;
    if (content_units == usvg::Units::ObjectBoundingBox) {
        auto bbox = object_bbox();
        if (!bbox) {
            // "Masking of zero-sized shapes is not allowed."
            return nullptr;
        }

        auto g = std::make_shared<Group>();
        g->transform = Transform::from_bbox(*bbox);
        // Make sure to set `abs_transform`, because it must propagate to all
        // children.
        g->abs_transform = g->transform;
        subroot = g;
    }

    {
        // Prefer `subroot` to `mask.root`.
        Group& real_root = subroot ? *subroot : *out->root;
        converter::State mask_state = state; // Rust passes `state` by reference; C++ needs a mutable copy
        converter::convert_children(node, mask_state, cache, real_root);

        // A mask without children at this point is invalid.
        // Only masks with zero bbox and `objectBoundingBox` can be empty.
        if (!real_root.has_children()) return nullptr;
    }

    if (subroot) {
        out->root->children.push_back(Node{subroot});
    }

    usvg::parser::paint_server::update_paint_servers(*out->root, Transform::identity(),
                                                     std::nullopt, std::nullopt, cache);

    cache.masks[id_copy] = out;
    return out;
}

} // namespace usvg::parser::mask
