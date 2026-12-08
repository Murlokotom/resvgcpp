// Port of usvg/src/parser/clippath.rs

#include "parser/clippath.hpp"

#include <optional>
#include <utility>

#include "parser/svgtree/mod.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/funciri.hpp"
#include "svgtypes/src/transform.hpp"
#include "svgtypes/src/transform_origin.hpp"
#include "tiny-skia-path/src/transform.hpp"

namespace usvg::parser::clippath {

namespace {

// Port of converter.rs SvgNode::resolve_transform.
// (C++ deviation: duplicated here because converter.cpp keeps it in an anonymous
// namespace; convert_clip_path_elements is provided by converter.cpp.)
tiny_skia_path::Transform node_resolve_transform(const svgtree::Node& node, svgtree::AId transform_aid,
                                                 const converter::State& state) {
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    if (auto a = node.attribute(transform_aid)) {
        auto ts = svgtypes::transform_from_str(*a);
        if (ts.is_ok()) {
            const auto& t = ts.unwrap();
            transform = tiny_skia_path::Transform::from_row(
                static_cast<float>(t.a), static_cast<float>(t.b),
                static_cast<float>(t.c), static_cast<float>(t.d),
                static_cast<float>(t.e), static_cast<float>(t.f));
            if (!transform.is_finite()) transform = tiny_skia_path::Transform::identity();
        }
    }

    std::optional<svgtypes::TransformOrigin> transform_origin;
    if (auto to = node.attribute(svgtree::AId::TransformOrigin)) {
        auto parsed = svgtypes::transform_origin_from_str(*to);
        if (auto v = std::get_if<svgtypes::TransformOrigin>(&parsed)) transform_origin = *v;
    }
    if (!transform_origin) {
        // The root SVG uses the CSS initial origin; other SVG elements use (0, 0).
        bool is_root_svg = node.has_tag_name(svgtree::EId::Svg) && node.parent_element().is_null();
        if (is_root_svg) {
            transform_origin = svgtypes::TransformOrigin::new_(
                svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent),
                svgtypes::Length::new_(50.0, svgtypes::LengthUnit::Percent),
                svgtypes::Length::zero());
        }
    }

    if (transform_origin) {
        float dx = units::convert_length(transform_origin->x_offset, node, svgtree::AId::Width,
                                         usvg::Units::UserSpaceOnUse, state);
        float dy = units::convert_length(transform_origin->y_offset, node, svgtree::AId::Height,
                                         usvg::Units::UserSpaceOnUse, state);
        transform = tiny_skia_path::Transform::identity()
            .pre_translate(dx, dy)
            .pre_concat(transform)
            .pre_translate(-dx, -dy);
    }

    return transform;
}

// Port of clippath.rs resolve_clip_path_transform.
std::optional<tiny_skia_path::Transform> resolve_clip_path_transform(const svgtree::Node& node,
                                                                     const converter::State& state) {
    // Do not use Node::attribute::<Transform>, because it will always
    // return a valid transform.
    auto value = node.attribute(svgtree::AId::Transform);
    if (!value) return tiny_skia_path::Transform::identity();

    auto parsed = svgtypes::transform_from_str(*value);
    if (!parsed.is_ok()) {
        // log::warn!("Failed to parse {} value: '{}'.", AId::Transform, value);
        return std::nullopt;
    }
    const auto& t = parsed.unwrap();

    tiny_skia_path::Transform ts = tiny_skia_path::Transform::from_row(
        static_cast<float>(t.a), static_cast<float>(t.b),
        static_cast<float>(t.c), static_cast<float>(t.d),
        static_cast<float>(t.e), static_cast<float>(t.f));

    if (ts.is_valid()) {
        return node_resolve_transform(node, svgtree::AId::Transform, state);
    }
    return std::nullopt;
}

} // namespace

// Port of clippath.rs convert.
std::shared_ptr<ClipPath> convert(const svgtree::Node& node, const converter::State& state,
                                  const std::function<std::optional<NonZeroRect>()>& object_bbox,
                                  converter::Cache& cache) {
    // v0.51.0 (003d2fe6) removed the up-front `tag_name() != ClipPath` guard:
    // `convert` is also reached for elements that merely carry a `clip-path`
    // attribute, and the check now applies to the *reference* instead (below).
    // Dropping it here is what makes a `clip-path` on a `<g>`/`<rect>` with no
    // own `<clipPath>` resolve correctly.

    // The whole clip path should be ignored when a transform is invalid.
    auto transform_opt = resolve_clip_path_transform(node, state);
    if (!transform_opt) return nullptr;
    tiny_skia_path::Transform transform = *transform_opt;

    usvg::Units units = usvg::Units::UserSpaceOnUse;
    if (auto u = node.attribute(svgtree::AId::ClipPathUnits)) {
        if (*u == "objectBoundingBox") units = usvg::Units::ObjectBoundingBox;
    }

    // Check if this element was already converted.
    //
    // Only `userSpaceOnUse` clipPaths can be shared,
    // because `objectBoundingBox` one will be converted into user one
    // and will become node-specific.
    bool cacheable = units == usvg::Units::UserSpaceOnUse;
    if (cacheable) {
        if (auto it = cache.clip_paths.find(std::string(node.element_id())); it != cache.clip_paths.end()) {
            return it->second;
        }
    }

    if (units == usvg::Units::ObjectBoundingBox) {
        auto bbox = object_bbox();
        if (!bbox) {
            // log::warn!("Clipping of zero-sized shapes is not allowed.");
            return nullptr;
        }

        tiny_skia_path::Transform ts = tiny_skia_path::Transform::from_bbox(*bbox);
        transform = transform.pre_concat(ts);
    }

    // Resolve linked clip path.
    std::shared_ptr<ClipPath> clip_path;
    // Port of `node.attribute::<SvgNode>(AId::ClipPath).filter(|link| ...)`.
    // v0.51.0 (003d2fe6): the reference must itself be a `<clipPath>`; the
    // filter drops it *before* the validity check below, so a link to anything
    // else simply leaves `clip_path` empty instead of invalidating the clip.
    if (auto link_value = node.attribute(svgtree::AId::ClipPath)) {
        auto iri = svgtypes::FuncIRI::from_str(*link_value);
        if (iri.is_ok()) {
            svgtree::Node link = node.document()->element_by_id(iri.unwrap().value);
            if (!link.is_null() && link.tag_name() == svgtree::EId::ClipPath) {
                clip_path = convert(link, state, object_bbox, cache);

                // Linked `clipPath` must be valid.
                if (!clip_path) {
                    return nullptr;
                }
            }
        }
    }

    std::string id_str(node.element_id());
    if (id_str.empty()) return nullptr; // NonEmptyString::new fails on empty
    NonEmptyString id{id_str};
    // Generate ID only when we're parsing `objectBoundingBox` clip for the second time.
    if (!cacheable && cache.clip_paths.count(id.get())) {
        id = cache.gen_clip_path_id();
        id_str = id.get();
    }

    auto clip = std::make_shared<ClipPath>();
    clip->id = id;
    clip->transform = transform;
    clip->clip_path = clip_path;
    clip->root = std::make_shared<Group>();

    converter::State clip_state = state;
    clip_state.parent_clip_path = std::make_shared<svgtree::Node>(node);
    converter::convert_clip_path_elements(node, clip_state, cache, *clip->root);

    if (clip->root->has_children()) {
        cache.clip_paths[id_str] = clip;
        return clip;
    }
    // A clip path without children is invalid.
    return nullptr;
}

} // namespace usvg::parser::clippath
