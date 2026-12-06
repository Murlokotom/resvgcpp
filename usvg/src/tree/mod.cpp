// Port of usvg/src/tree/mod.rs (partial, incremental)

/*
Rust source (reference, usvg/src/tree/mod.rs): upstream resvg usvg tree/mod.rs.
Ported incrementally: core enums/structs, basic helpers. Full API/bounding-box/cache behavior TBD.
*/

#include "mod.hpp"
#include "text.hpp"
#include "filter.hpp"

#include <cmath>
#include <limits>
#include <span>

#include "imagesize/src/lib.hpp"

namespace usvg {

StrokeMiterlimit StrokeMiterlimit::new_(float n) {
    if (!std::isfinite(n) || !(n >= 1.0f)) n = 1.0f;
    return {n};
}

bool Paint::operator==(const Paint& o) const {
    if (kind != o.kind) return false;
    switch (kind) {
        case Kind::Color: return color == o.color;
        case Kind::LinearGradient: return linear_gradient == o.linear_gradient;
        case Kind::RadialGradient: return radial_gradient == o.radial_gradient;
        case Kind::Pattern: return pattern == o.pattern;
    }
    return false;
}

tiny_skia_path::Stroke Stroke::to_tiny_skia() const {
    tiny_skia_path::Stroke s;
    s.width = width.get();
    s.miter_limit = miterlimit.get();
    switch (linecap) {
        case LineCap::Butt: s.line_cap = tiny_skia_path::LineCap::Butt; break;
        case LineCap::Round: s.line_cap = tiny_skia_path::LineCap::Round; break;
        case LineCap::Square: s.line_cap = tiny_skia_path::LineCap::Square; break;
    }
    switch (linejoin) {
        case LineJoin::Miter: s.line_join = tiny_skia_path::LineJoin::Miter; break;
        case LineJoin::MiterClip: s.line_join = tiny_skia_path::LineJoin::MiterClip; break;
        case LineJoin::Round: s.line_join = tiny_skia_path::LineJoin::Round; break;
        case LineJoin::Bevel: s.line_join = tiny_skia_path::LineJoin::Bevel; break;
    }
    if (dasharray && !dasharray->empty()) {
        s.dash = tiny_skia_path::StrokeDash::new_(*dasharray, dashoffset);
    }
    return s;
}

// Port of tree/mod.rs ClipPath::empty.
ClipPath ClipPath::empty(NonEmptyString id) {
    ClipPath p;
    p.id = std::move(id);
    p.transform = tiny_skia_path::Transform::identity();
    p.clip_path = nullptr;
    p.root = std::make_shared<Group>();
    return p;
}

bool Group::should_isolate() const {
    return isolate || opacity.get() != 1.0f || clip_path || mask || !filters.empty() || blend_mode != BlendMode::Normal;
}

// Port of tree/mod.rs subroots (Group only for now; Text/Image TODO).
static void group_subroots(const Group& group, std::vector<const Group*>& out);

// Port of tree/mod.rs Node::subroots.
void Node::subroots(std::vector<const Group*>& out) const {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&v)) {
        if (*g) group_subroots(**g, out);
    } else if (auto* p = std::get_if<std::shared_ptr<Path>>(&v)) {
        if (*p) (*p)->subroots(out);
    } else if (auto* i = std::get_if<std::shared_ptr<Image>>(&v)) {
        if (*i) (*i)->subroots(out);
    } else if (auto* t = std::get_if<std::shared_ptr<Text>>(&v)) {
        if (*t) (*t)->subroots(out);
    }
}

// Port of tree/mod.rs Path::subroots (fill/stroke Pattern roots).
void Path::subroots(std::vector<const Group*>& out) const {
    if (fill && fill->paint.kind == Paint::Kind::Pattern && fill->paint.pattern) {
        if (fill->paint.pattern->root) out.push_back(fill->paint.pattern->root.get());
    }
    if (stroke && stroke->paint.kind == Paint::Kind::Pattern && stroke->paint.pattern) {
        if (stroke->paint.pattern->root) out.push_back(stroke->paint.pattern->root.get());
    }
}

// Port of tree/mod.rs Path::bounding_box.
std::optional<tiny_skia_path::Rect> Path::bounding_box() const {
    if (!data) return std::nullopt;
    return data->compute_tight_bounds();
}

// Port of tree/mod.rs Path::abs_bounding_box.
std::optional<tiny_skia_path::Rect> Path::abs_bounding_box() const {
    if (!data) return std::nullopt;
    if (abs_transform.has_skew()) {
        auto abs_data = data->transform(abs_transform);
        if (!abs_data) return std::nullopt;
        return abs_data->compute_tight_bounds();
    }
    // A transform without a skew can be performed just on a bbox.
    auto bb = bounding_box();
    if (!bb) return std::nullopt;
    return bb->transform(abs_transform);
}

// Port of tree/mod.rs Path::calculate_stroke_bbox.
static std::optional<tiny_skia_path::Rect> calculate_stroke_bbox(const Stroke* stroke,
                                                                 const tiny_skia_path::Path& path) {
    if (!stroke) return std::nullopt;
    tiny_skia_path::Stroke ts = stroke->to_tiny_skia();
    // According to the spec, dash should not be accounted during bbox calculation.
    ts.dash = std::nullopt;

    // Expensive, but there is not much we can do about it.
    if (auto stroked_path = path.stroke(ts, 1.0f)) {
        return stroked_path->compute_tight_bounds();
    }
    return std::nullopt;
}

// Port of tree/mod.rs Path::stroke_bounding_box.
std::optional<tiny_skia_path::Rect> Path::stroke_bounding_box() const {
    if (!data) return std::nullopt;
    if (auto r = calculate_stroke_bbox(stroke ? &*stroke : nullptr, *data)) {
        return r;
    }
    return bounding_box();
}

// Port of tree/mod.rs Path::abs_stroke_bounding_box.
std::optional<tiny_skia_path::Rect> Path::abs_stroke_bounding_box() const {
    if (!data) return std::nullopt;
    if (!stroke) {
        return abs_bounding_box();
    }
    if (abs_transform.has_skew()) {
        auto abs_data = data->transform(abs_transform);
        if (!abs_data) return abs_bounding_box();
        if (auto r = calculate_stroke_bbox(&*stroke, *abs_data)) {
            return r;
        }
        return abs_bounding_box();
    }
    auto sb = stroke_bounding_box();
    if (!sb) return std::nullopt;
    return sb->transform(abs_transform);
}

// Port of tree/mod.rs ImageKind::actual_size.
std::optional<tiny_skia_path::Size> ImageKind::actual_size() const {
    if (kind == ImageKindKind::SVG) {
        if (!svg) return std::nullopt;
        return svg->size;
    }
    if (!data) return std::nullopt;
    auto size = imagesize::blob_size(std::span<const uint8_t>(data->data(), data->size()));
    if (!size) {
        // log::warn!("Image has an invalid size. Skipped.");
        return std::nullopt;
    }
    // Port of: `if size.width > f32::MAX as usize` / same for height.
    // In Rust `f32::MAX as usize` saturates to `usize::MAX`, so this check can
    // never trigger. `static_cast<size_t>(f32 max)` in C++ is UB (it produced 0
    // on x86-64, rejecting every image), so keep the saturating semantics:
    // only sizes above `usize::MAX` (impossible for a `size_t`) are rejected.
    return tiny_skia_path::Size::from_wh(static_cast<float>(size->width),
                                         static_cast<float>(size->height));
}

// Port of tree/mod.rs Image::bounding_box.
tiny_skia_path::Rect Image::bounding_box() const {
    return size.to_rect(0.0f, 0.0f).value();
}

// Port of tree/mod.rs Image::abs_bounding_box.
tiny_skia_path::Rect Image::abs_bounding_box_get() const {
    return abs_bounding_box.to_rect();
}

// Port of tree/mod.rs Image::subroots.
void Image::subroots(std::vector<const Group*>& out) const {
    if (kind.kind == ImageKindKind::SVG && kind.svg && kind.svg->root) {
        out.push_back(kind.svg->root.get());
    }
}

// Port of tree/mod.rs Node::to_parent_coordinates.
tiny_skia_path::Rect Group::node_to_parent_coordinates(const Node& node, tiny_skia_path::Rect rect) {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
        if (*g) {
            auto transformed = rect.transform((*g)->transform);
            if (transformed) return *transformed;
        }
    }
    return rect;
}

// Port of tree/mod.rs Node::bounding_box dispatch.
std::optional<tiny_skia_path::Rect> Group::node_bounding_box(const Node& node) {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
        return *g ? (*g)->bounding_box() : std::nullopt;
    }
    if (auto* p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
        return *p ? (*p)->bounding_box() : std::nullopt;
    }
    if (auto* i = std::get_if<std::shared_ptr<Image>>(&node.v)) {
        return *i ? std::make_optional((*i)->bounding_box()) : std::nullopt;
    }
    if (auto* t = std::get_if<std::shared_ptr<Text>>(&node.v)) {
        return *t ? std::make_optional((*t)->bounding_box) : std::nullopt;
    }
    return std::nullopt;
}

// Port of tree/mod.rs Node::abs_bounding_box dispatch.
std::optional<tiny_skia_path::Rect> Group::node_abs_bounding_box(const Node& node) {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
        return *g ? (*g)->abs_bounding_box() : std::nullopt;
    }
    if (auto* p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
        return *p ? (*p)->abs_bounding_box() : std::nullopt;
    }
    if (auto* i = std::get_if<std::shared_ptr<Image>>(&node.v)) {
        return *i ? std::make_optional((*i)->abs_bounding_box_get()) : std::nullopt;
    }
    if (auto* t = std::get_if<std::shared_ptr<Text>>(&node.v)) {
        return *t ? std::make_optional((*t)->abs_bounding_box) : std::nullopt;
    }
    return std::nullopt;
}

// Port of tree/mod.rs Node::stroke_bounding_box dispatch.
std::optional<tiny_skia_path::Rect> Group::node_stroke_bounding_box(const Node& node) {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
        return *g ? (*g)->stroke_bounding_box() : std::nullopt;
    }
    if (auto* p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
        return *p ? (*p)->stroke_bounding_box() : std::nullopt;
    }
    if (auto* i = std::get_if<std::shared_ptr<Image>>(&node.v)) {
        // Image cannot be stroked.
        return *i ? node_bounding_box(node) : std::nullopt;
    }
    if (auto* t = std::get_if<std::shared_ptr<Text>>(&node.v)) {
        return *t ? std::make_optional((*t)->stroke_bounding_box) : std::nullopt;
    }
    return std::nullopt;
}

// Port of tree/mod.rs Node::abs_stroke_bounding_box dispatch.
std::optional<tiny_skia_path::Rect> Group::node_abs_stroke_bounding_box(const Node& node) {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
        return *g ? (*g)->abs_stroke_bounding_box() : std::nullopt;
    }
    if (auto* p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
        return *p ? (*p)->abs_stroke_bounding_box() : std::nullopt;
    }
    if (auto* i = std::get_if<std::shared_ptr<Image>>(&node.v)) {
        // Image cannot be stroked.
        return *i ? std::make_optional((*i)->abs_bounding_box_get()) : std::nullopt;
    }
    if (auto* t = std::get_if<std::shared_ptr<Text>>(&node.v)) {
        return *t ? std::make_optional((*t)->abs_stroke_bounding_box) : std::nullopt;
    }
    return std::nullopt;
}

// Port of tree/mod.rs Node::abs_layer_bounding_box.
std::optional<tiny_skia_path::NonZeroRect> Group::node_abs_layer_bounding_box(const Node& node) {
    if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
        return *g ? (*g)->abs_layer_bounding_box() : std::nullopt;
    }
    if (auto* p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
        // Hor/ver path without stroke can return None. This is expected.
        if (!*p) return std::nullopt;
        auto bb = (*p)->abs_bounding_box();
        if (!bb) return std::nullopt;
        return bb->to_non_zero_rect();
    }
    if (auto* i = std::get_if<std::shared_ptr<Image>>(&node.v)) {
        if (!*i) return std::nullopt;
        return (*i)->abs_bounding_box_get().to_non_zero_rect();
    }
    if (auto* t = std::get_if<std::shared_ptr<Text>>(&node.v)) {
        if (!*t) return std::nullopt;
        return (*t)->abs_bounding_box.to_non_zero_rect();
    }
    return std::nullopt;
}

// Port of tree/mod.rs Group::union_of_children.
template <typename F>
static std::optional<tiny_skia_path::Rect> union_of_children(const Group& group, F&& f) {
    BBox bbox;
    for (const Node& child : group.children) {
        if (auto c_bbox = f(child)) {
            bbox = bbox.expand(*c_bbox);
        }
    }
    return bbox.to_rect();
}

// Port of tree/mod.rs Group::bounding_box.
std::optional<tiny_skia_path::Rect> Group::bounding_box() const {
    return union_of_children(*this, [](const Node& child) {
        auto bb = node_bounding_box(child);
        if (!bb) return std::optional<tiny_skia_path::Rect>{};
        return std::make_optional(node_to_parent_coordinates(child, *bb));
    });
}

// Port of tree/mod.rs Group::abs_bounding_box.
std::optional<tiny_skia_path::Rect> Group::abs_bounding_box() const {
    return union_of_children(*this, [](const Node& child) {
        return node_abs_bounding_box(child);
    });
}

// Port of tree/mod.rs Group::stroke_bounding_box.
std::optional<tiny_skia_path::Rect> Group::stroke_bounding_box() const {
    return union_of_children(*this, [](const Node& child) {
        auto bb = node_stroke_bounding_box(child);
        if (!bb) return std::optional<tiny_skia_path::Rect>{};
        return std::make_optional(node_to_parent_coordinates(child, *bb));
    });
}

// Port of tree/mod.rs Group::abs_stroke_bounding_box.
std::optional<tiny_skia_path::Rect> Group::abs_stroke_bounding_box() const {
    return union_of_children(*this, [](const Node& child) {
        return node_abs_stroke_bounding_box(child);
    });
}

// Port of tree/mod.rs Group::filters_bounding_box.
std::optional<tiny_skia_path::NonZeroRect> Group::filters_bounding_box() const {
    BBox full_region;
    for (const auto& filter : filters) {
        if (filter) {
            full_region = full_region.expand(filter->rect());
        }
    }
    return full_region.to_non_zero_rect();
}

// Port of tree/mod.rs Group::calculate_layer_bounding_box.
static std::optional<tiny_skia_path::NonZeroRect> calculate_layer_bounding_box(const Group& group) {
    // Filter bbox has a higher priority than layers bbox.
    if (auto fb = group.filters_bounding_box()) {
        return fb;
    }

    // Port of Group::union_of_children with the layer/stroke bbox dispatch.
    std::optional<tiny_skia_path::Rect> layer_bbox;
    for (const Node& child : group.children) {
        std::optional<tiny_skia_path::Rect> child_bbox;
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&child.v)) {
            if (!*g) continue;
            auto lb = (*g)->layer_bounding_box();
            if (!lb) continue;
            auto tr = lb->transform((*g)->transform);
            if (!tr) continue;
            child_bbox = tr->to_rect();
        } else {
            child_bbox = Group::node_stroke_bounding_box(child);
        }
        if (!child_bbox) continue;

        if (layer_bbox) {
            layer_bbox = layer_bbox->join(*child_bbox);
        } else {
            layer_bbox = child_bbox;
        }
    }
    if (!layer_bbox) return std::nullopt;

    // Nothing outside the clip path is visible. Filtered groups use their filter
    // region instead, because filters are applied before clipping.
    // The clip's stroke bounding box is used because, unlike the object one,
    // it covers the glyph outlines of text.
    if (group.clip_path && group.clip_path->root) {
        auto clip_bbox = group.clip_path->root->stroke_bounding_box();
        if (!clip_bbox) return std::nullopt;
        auto clip_tr = clip_bbox->transform(group.clip_path->transform);
        if (!clip_tr) return std::nullopt;
        layer_bbox = layer_bbox->intersect(*clip_tr);
        if (!layer_bbox) return std::nullopt;
    }

    return layer_bbox->to_non_zero_rect();
}

// Port of tree/mod.rs Group::layer_bounding_box.
std::optional<tiny_skia_path::NonZeroRect> Group::layer_bounding_box() const {
    return calculate_layer_bounding_box(*this);
}

// Port of tree/mod.rs Group::abs_layer_bounding_box.
std::optional<tiny_skia_path::NonZeroRect> Group::abs_layer_bounding_box() const {
    auto lb = layer_bounding_box();
    if (!lb) return std::nullopt;
    return lb->transform(abs_transform);
}

// Port of tree/mod.rs subroots (Group only for now; Text/Image TODO).
static void group_subroots(const Group& group, std::vector<const Group*>& out);
// Port of tree/mod.rs Group::collect_clip_paths.
void Group::collect_clip_paths(std::vector<std::shared_ptr<ClipPath>>& clip_paths) const {
    for (const Node& node : children) {
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g && (*g)->clip_path) {
                const auto& clip = (*g)->clip_path;
                bool found = false;
                for (const auto& other : clip_paths) {
                    if (other == clip) { found = true; break; }
                }
                if (!found) clip_paths.push_back(clip);

                if (clip->clip_path) {
                    const auto& sub_clip = clip->clip_path;
                    bool sub_found = false;
                    for (const auto& other : clip_paths) {
                        if (other == sub_clip) { sub_found = true; break; }
                    }
                    if (!sub_found) clip_paths.push_back(sub_clip);
                }
            }
        }

        std::vector<const Group*> subroots;
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) group_subroots(**g, subroots);
        }
        for (const Group* subroot : subroots) subroot->collect_clip_paths(clip_paths);

        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) (*g)->collect_clip_paths(clip_paths);
        }
    }
}

// Port of tree/mod.rs Group::collect_masks.
void Group::collect_masks(std::vector<std::shared_ptr<Mask>>& masks) const {
    for (const Node& node : children) {
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g && (*g)->mask) {
                const auto& mask = (*g)->mask;
                bool found = false;
                for (const auto& other : masks) {
                    if (other == mask) { found = true; break; }
                }
                if (!found) masks.push_back(mask);

                if (mask->mask) {
                    const auto& sub_mask = mask->mask;
                    bool sub_found = false;
                    for (const auto& other : masks) {
                        if (other == sub_mask) { sub_found = true; break; }
                    }
                    if (!sub_found) masks.push_back(sub_mask);
                }
            }
        }

        std::vector<const Group*> subroots;
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) group_subroots(**g, subroots);
        }
        for (const Group* subroot : subroots) subroot->collect_masks(masks);

        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) (*g)->collect_masks(masks);
        }
    }
}

// Port of tree/mod.rs Group::collect_filters.
void Group::collect_filters(std::vector<std::shared_ptr<Filter>>& filters) const {
    for (const Node& node : children) {
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) {
                for (const auto& filter : (*g)->filters) {
                    bool found = false;
                    for (const auto& other : filters) {
                        if (other == filter) { found = true; break; }
                    }
                    if (!found) filters.push_back(filter);
                }
            }
        }

        std::vector<const Group*> subroots;
        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) group_subroots(**g, subroots);
        }
        for (const Group* subroot : subroots) subroot->collect_filters(filters);

        if (auto* g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) (*g)->collect_filters(filters);
        }
    }
}

const std::string& Node::id() const {
    static const std::string empty;
    return std::visit([&](auto const& p) -> const std::string& {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, std::shared_ptr<Group>>) return p ? p->id : empty;
        else if constexpr (std::is_same_v<T, std::shared_ptr<Path>>) return p ? p->id : empty;
        else if constexpr (std::is_same_v<T, std::shared_ptr<Image>>) return p ? p->id : empty;
        else if constexpr (std::is_same_v<T, std::shared_ptr<Text>>) return p ? p->id : empty;
        return empty;
    }, v);
}

tiny_skia_path::Transform Node::abs_transform() const {
    return std::visit([](auto const& p) { return p ? p->abs_transform : tiny_skia_path::Transform::identity(); }, v);
}

// Port of tree/mod.rs subroots (Group only for now; Text/Image TODO).
static void group_subroots(const Group& group, std::vector<const Group*>& out) {
    if (group.clip_path) {
        out.push_back(group.clip_path->root.get());
        if (group.clip_path->clip_path) {
            out.push_back(group.clip_path->clip_path->root.get());
        }
    }
    if (group.mask) {
        out.push_back(group.mask->root.get());
        if (group.mask->mask) {
            out.push_back(group.mask->mask->root.get());
        }
    }
    // Filter feImage subroots are TODO.
}

// Port of tree/mod.rs loop_over_paint_servers.
static void loop_over_paint_servers(const Group& parent, std::vector<const Paint*>& out) {
    for (const Node& node : parent.children) {
        if (auto g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) loop_over_paint_servers(**g, out);
        } else if (auto p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
            if (*p) {
                if (p->get()->fill) out.push_back(&p->get()->fill->paint);
                if (p->get()->stroke) out.push_back(&p->get()->stroke->paint);
            }
        }
        // Image/Text nodes are TODO (no paint servers on Image; Text uses flattened).

        std::vector<const Group*> subroots;
        if (auto g = std::get_if<std::shared_ptr<Group>>(&node.v)) {
            if (*g) group_subroots(**g, subroots);
        } else if (auto p = std::get_if<std::shared_ptr<Path>>(&node.v)) {
            // Path has no subroots.
        }
        for (const Group* subroot : subroots) loop_over_paint_servers(*subroot, out);
    }
}

void Tree::collect_paint_servers() {
    std::vector<const Paint*> paints;
    loop_over_paint_servers(*root, paints);

    for (const Paint* paint : paints) {
        switch (paint->kind) {
            case Paint::Kind::Color: break;
            case Paint::Kind::LinearGradient: {
                const auto& lg = paint->linear_gradient;
                bool found = false;
                for (const auto& other : linear_gradients) {
                    if (other == lg) { found = true; break; }
                }
                if (!found) linear_gradients.push_back(lg);
                break;
            }
            case Paint::Kind::RadialGradient: {
                const auto& rg = paint->radial_gradient;
                bool found = false;
                for (const auto& other : radial_gradients) {
                    if (other == rg) { found = true; break; }
                }
                if (!found) radial_gradients.push_back(rg);
                break;
            }
            case Paint::Kind::Pattern: {
                const auto& patt = paint->pattern;
                bool found = false;
                for (const auto& other : patterns) {
                    if (other == patt) { found = true; break; }
                }
                if (!found) patterns.push_back(patt);
                break;
            }
        }
    }
}

} // namespace usvg
