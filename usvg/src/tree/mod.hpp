// Port of usvg/src/tree/mod.rs (partial, incremental)

#pragma once

#include "geom.hpp"
#include "../../../filtra_types/src/lib.hpp"
#include <path.hpp>
#include <rect.hpp>
#include <size.hpp>
#include <transform.hpp>
#include <stroker.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace usvg {

using strict_num_approx_eq_ulps_f32 = float; // placeholder; proper strict-num port TBD

struct NonEmptyString {
    std::string value;
    static std::optional<NonEmptyString> new_(std::string s) {
        bool empty = true;
        for (char c : s) if (!(c==' '||c=='\t'||c=='\n'||c=='\r')) { empty = false; break; }
        if (empty) return std::nullopt;
        return NonEmptyString{std::move(s)};
    }
    const std::string& get() const { return value; }
};

struct NonZeroF32 {
    float value = 0.0f;
    static std::optional<NonZeroF32> new_(float n) {
        // approx_eq_ulps(0,4)
        if (approx_zero_ulps(n, 4)) return std::nullopt;
        return NonZeroF32{n};
    }
    float get() const { return value; }
};

enum class Units { UserSpaceOnUse, ObjectBoundingBox };

enum class Visibility { Visible, Hidden, Collapse };

enum class ShapeRendering { OptimizeSpeed, CrispEdges, GeometricPrecision };
inline bool shape_use_antialiasing(ShapeRendering r) { return r == ShapeRendering::GeometricPrecision; }

enum class TextRendering { OptimizeSpeed, OptimizeLegibility, GeometricPrecision };

enum class ImageRendering { OptimizeQuality, OptimizeSpeed, Smooth, HighQuality, CrispEdges, Pixelated };

enum class BlendMode { Normal, Multiply, Screen, Overlay, Darken, Lighten, ColorDodge, ColorBurn, HardLight, SoftLight, Difference, Exclusion, Hue, Saturation, Color, Luminosity, PlusLighter };

enum class ColorInterpolation { SRGB, LinearRGB };

enum class SpreadMethod { Pad, Reflect, Repeat };

struct StopOffset { float value = 0.0f; float get() const { return value; } };
struct Opacity { float value = 1.0f; float get() const { return value; } static Opacity one() { return {1.0f}; } };
struct StrokeWidth { float value = 1.0f; float get() const { return value; } };
struct StrokeMiterlimit { float value = 4.0f; float get() const { return value; } static StrokeMiterlimit new_(float n); };

enum class LineCap { Butt, Round, Square };
enum class LineJoin { Miter, MiterClip, Round, Bevel };
enum class FillRule { NonZero, EvenOdd };
enum class PaintOrder { FillAndStroke, StrokeAndFill };

struct Color { uint8_t red=0, green=0, blue=0; static Color new_rgb(uint8_t r,uint8_t g,uint8_t b){return {r,g,b};} static Color black(){return {0,0,0};} static Color white(){return {255,255,255};} bool operator==(const Color&) const=default; };

struct BaseGradient;
struct LinearGradient;
struct RadialGradient;
struct Pattern;
struct ClipPath;
struct Mask;
struct Group;
struct Path;
struct Image; // defined below

// Defined in tree/filter.hpp.
struct Filter;
struct Text;
struct Node;

struct Paint {
    enum class Kind { Color, LinearGradient, RadialGradient, Pattern } kind = Kind::Color;
    Color color{};
    std::shared_ptr<LinearGradient> linear_gradient;
    std::shared_ptr<RadialGradient> radial_gradient;
    std::shared_ptr<Pattern> pattern;
    bool operator==(const Paint& o) const;
};

struct Stop { StopOffset offset{}; Color color{}; Opacity opacity{}; };

struct BaseGradient {
    NonEmptyString id{""};
    Units units = Units::ObjectBoundingBox;
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    SpreadMethod spread_method = SpreadMethod::Pad;
    ColorInterpolation color_interpolation = ColorInterpolation::LinearRGB;
    std::vector<Stop> stops;

    const std::string& id_get() const { return id.get(); }
};

struct LinearGradient {
    BaseGradient base;
    float x1=0,y1=0,x2=1,y2=0;
};

struct RadialGradient {
    BaseGradient base;
    float cx=0.5f, cy=0.5f, r=0.5f, fx=0.5f, fy=0.5f, fr=0.0f;
};

struct Pattern {
    NonEmptyString id{""};
    Units units = Units::ObjectBoundingBox;
    Units content_units = Units::UserSpaceOnUse;
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    tiny_skia_path::NonZeroRect rect = *tiny_skia_path::NonZeroRect::from_xywh(0,0,1,1);
    std::optional<ViewBox> view_box;
    std::shared_ptr<Group> root;
};

enum class ContextElement { UseNode, PathNode };

struct Fill {
    Paint paint;
    Opacity opacity = Opacity::one();
    FillRule rule = FillRule::NonZero;
    std::optional<ContextElement> context_element;
};

struct Stroke {
    Paint paint;
    std::optional<std::vector<float>> dasharray;
    float dashoffset = 0.0f;
    StrokeMiterlimit miterlimit = StrokeMiterlimit::new_(4.0f);
    Opacity opacity = Opacity::one();
    StrokeWidth width{1.0f};
    LineCap linecap = LineCap::Butt;
    LineJoin linejoin = LineJoin::Miter;
    std::optional<ContextElement> context_element;

    tiny_skia_path::Stroke to_tiny_skia() const;
};

struct ClipPath {
    NonEmptyString id{""};
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    std::shared_ptr<ClipPath> clip_path;
    std::shared_ptr<Group> root;

    // Port of tree/mod.rs ClipPath::empty.
    static ClipPath empty(NonEmptyString id);
};

enum class MaskType { Luminance, Alpha };

struct Mask {
    NonEmptyString id{""};
    tiny_skia_path::NonZeroRect rect = *tiny_skia_path::NonZeroRect::from_xywh(0,0,1,1);
    MaskType kind = MaskType::Luminance;
    ColorInterpolation color_interpolation = ColorInterpolation::LinearRGB;
    std::shared_ptr<Mask> mask;
    std::shared_ptr<Group> root;
};

struct Node {
    std::variant<std::shared_ptr<Group>, std::shared_ptr<Path>, std::shared_ptr<Image>, std::shared_ptr<Text>> v;
    const std::string& id() const;
    tiny_skia_path::Transform abs_transform() const;

    // Port of tree/mod.rs Node::subroots.
    void subroots(std::vector<const Group*>& out) const;
};

// Port of tree/mod.rs GroupBoundingBoxes.
//
// C++ deviation: Rust uses six `OnceLock`s (lazy, cached, interior mutable).
// The C++ port keeps the same six `std::optional` slots but fills them eagerly
// on first access via a mutable cache holder (`Group::bounding_boxes`). The
// semantics are the same: a slot is computed at most once and the result is
// reused, including the "computed and empty" (`std::nullopt`) case, which is
// why each slot has an accompanying `*_computed` flag.
struct GroupBoundingBoxes {
    std::optional<tiny_skia_path::Rect> bounding_box;
    bool bounding_box_computed = false;
    std::optional<tiny_skia_path::Rect> abs_bounding_box;
    bool abs_bounding_box_computed = false;
    std::optional<tiny_skia_path::Rect> stroke_bounding_box;
    bool stroke_bounding_box_computed = false;
    std::optional<tiny_skia_path::Rect> abs_stroke_bounding_box;
    bool abs_stroke_bounding_box_computed = false;
    std::optional<tiny_skia_path::NonZeroRect> layer_bounding_box;
    bool layer_bounding_box_computed = false;
    std::optional<tiny_skia_path::NonZeroRect> abs_layer_bounding_box;
    bool abs_layer_bounding_box_computed = false;
};

struct Group {
    std::string id;
    tiny_skia_path::Transform transform = tiny_skia_path::Transform::identity();
    tiny_skia_path::Transform abs_transform = tiny_skia_path::Transform::identity();
    Opacity opacity = Opacity::one();
    BlendMode blend_mode = BlendMode::Normal;
    bool isolate = false;
    std::shared_ptr<ClipPath> clip_path;
    bool is_context_element = false;
    std::shared_ptr<Mask> mask;
    std::vector<std::shared_ptr<Filter>> filters;
    std::vector<Node> children;

    // Calculated from `children` on first access and cached (tree/mod.rs
    // `bounding_boxes`). Mutable because the Rust original uses `OnceLock`.
    mutable GroupBoundingBoxes bounding_boxes;

    // Port of tree/mod.rs Group::empty.
    static Group empty() { return Group{}; }

    bool has_children() const { return !children.empty(); }
    bool should_isolate() const;

    // Port of tree/mod.rs Group bounding-box methods (computed lazily, cached).
    std::optional<tiny_skia_path::Rect> bounding_box() const;
    std::optional<tiny_skia_path::Rect> abs_bounding_box() const;
    std::optional<tiny_skia_path::Rect> stroke_bounding_box() const;
    std::optional<tiny_skia_path::Rect> abs_stroke_bounding_box() const;

    // Port of tree/mod.rs Group::layer_bounding_box / abs_layer_bounding_box /
    // filters_bounding_box (used by resvg render layers).
    std::optional<tiny_skia_path::NonZeroRect> layer_bounding_box() const;
    std::optional<tiny_skia_path::NonZeroRect> abs_layer_bounding_box() const;
    std::optional<tiny_skia_path::NonZeroRect> filters_bounding_box() const;

    // Port of tree/mod.rs Group::subroots.
    void subroots(std::vector<const Group*>& out) const;

    // Port of tree/mod.rs Node::bounding_box / abs_bounding_box dispatch.
    static std::optional<tiny_skia_path::Rect> node_bounding_box(const Node& node);
    static std::optional<tiny_skia_path::Rect> node_abs_bounding_box(const Node& node);
    static std::optional<tiny_skia_path::Rect> node_stroke_bounding_box(const Node& node);
    static std::optional<tiny_skia_path::Rect> node_abs_stroke_bounding_box(const Node& node);
    // Port of tree/mod.rs Node::to_parent_coordinates.
    static tiny_skia_path::Rect node_to_parent_coordinates(const Node& node, tiny_skia_path::Rect rect);

    // Port of tree/mod.rs Node::abs_layer_bounding_box.
    static std::optional<tiny_skia_path::NonZeroRect> node_abs_layer_bounding_box(const Node& node);

    // Port of tree/mod.rs Group::collect_clip_paths (deduplicated by pointer identity).
    void collect_clip_paths(std::vector<std::shared_ptr<ClipPath>>& clip_paths) const;
    // Port of tree/mod.rs Group::collect_masks.
    void collect_masks(std::vector<std::shared_ptr<Mask>>& masks) const;
    // Port of tree/mod.rs Group::collect_filters.
    void collect_filters(std::vector<std::shared_ptr<Filter>>& filters) const;
};

struct PathBoundingBoxes; // impl later

struct Path {
    std::string id;
    bool visible = true;
    std::optional<Fill> fill;
    std::optional<Stroke> stroke;
    PaintOrder paint_order = PaintOrder::FillAndStroke;
    ShapeRendering rendering_mode = ShapeRendering::GeometricPrecision;
    std::shared_ptr<tiny_skia_path::Path> data;
    tiny_skia_path::Transform abs_transform = tiny_skia_path::Transform::identity();

    const tiny_skia_path::Path* data_get() const { return data.get(); }
    tiny_skia_path::Transform abs_transform_get() const { return abs_transform; }

    // Port of tree/mod.rs Path bounding-box methods.
    std::optional<tiny_skia_path::Rect> bounding_box() const;
    std::optional<tiny_skia_path::Rect> abs_bounding_box() const;
    std::optional<tiny_skia_path::Rect> stroke_bounding_box() const;
    std::optional<tiny_skia_path::Rect> abs_stroke_bounding_box() const;

    // Port of tree/mod.rs Path::subroots.
    void subroots(std::vector<const Group*>& out) const;

    // Port of tree/mod.rs Path::new_simple.
    static Path new_simple(std::shared_ptr<tiny_skia_path::Path> data) {
        Path p;
        p.visible = true;
        p.paint_order = PaintOrder::FillAndStroke;
        p.rendering_mode = ShapeRendering::GeometricPrecision;
        p.data = std::move(data);
        p.abs_transform = tiny_skia_path::Transform::identity();
        return p;
    }
};

enum class ImageKindKind { JPEG, PNG, GIF, WEBP, SVG };
struct Tree;

struct ImageKind {
    ImageKindKind kind = ImageKindKind::PNG;
    std::shared_ptr<std::vector<uint8_t>> data;
    std::shared_ptr<Tree> svg;

    // Port of tree/mod.rs ImageKind::actual_size: the raster size is sniffed
    // from the raw bytes (imagesize::blob_size); SVG uses the sub-tree size.
    std::optional<tiny_skia_path::Size> actual_size() const;
};

struct Image {
    std::string id;
    bool visible = true;
    tiny_skia_path::Size size = *tiny_skia_path::Size::from_wh(1,1);
    ImageRendering rendering_mode = ImageRendering::OptimizeQuality;
    ImageKind kind;
    tiny_skia_path::Transform abs_transform = tiny_skia_path::Transform::identity();
    tiny_skia_path::NonZeroRect abs_bounding_box = *tiny_skia_path::NonZeroRect::from_xywh(0,0,1,1);

    // Port of tree/mod.rs Image bounding-box methods.
    tiny_skia_path::Rect bounding_box() const;
    tiny_skia_path::Rect abs_bounding_box_get() const;

    // Port of tree/mod.rs Image::subroots.
    void subroots(std::vector<const Group*>& out) const;
};

struct Text; // defined in tree/text.hpp

struct Options; // forward decl, defined in parser/options.hpp
enum class ErrorKind; // forward decl, defined in parser/mod.hpp

struct Tree {
    tiny_skia_path::Size size = *tiny_skia_path::Size::from_wh(100,100);
    std::shared_ptr<Group> root;
    std::vector<std::shared_ptr<LinearGradient>> linear_gradients;
    std::vector<std::shared_ptr<RadialGradient>> radial_gradients;
    std::vector<std::shared_ptr<Pattern>> patterns;
    std::vector<std::shared_ptr<ClipPath>> clip_paths;
    std::vector<std::shared_ptr<Mask>> masks;
    std::vector<std::shared_ptr<struct Filter>> filters;

    // Port of parser/mod.rs Tree::from_data/from_str: on failure, `error_kind`
    // (when provided) receives the usvg::Error kind (parser/mod.hpp ErrorKind),
    // since the C++ port returns std::optional instead of Result.
    static std::optional<Tree> from_data(const uint8_t* data, size_t len, const Options& opt,
                                         ErrorKind* error_kind = nullptr);
    static std::optional<Tree> from_str(std::string_view text, const Options& opt,
                                        ErrorKind* error_kind = nullptr);
    // Port of parser/mod.rs Tree::from_data_nested: parses a nested (sub-tree)
    // SVG image; no resources directory and no string resolver.
    static std::optional<Tree> from_data_nested(const uint8_t* data, size_t len,
                                                const Options& opt,
                                                ErrorKind* error_kind = nullptr);

    // ---- Dynamic styling (not part of the Rust crate) ----
    //
    // Applies a CSS stylesheet to an already parsed tree, the way lunasvg's
    // `Document::applyStyleSheet` does: parse once, restyle, render, restyle
    // again. rust-libs/usvg has no equivalent, so this is a deliberate
    // extension; it is implemented by re-running the normal parse with the
    // accumulated stylesheets injected as `Options::style_sheet` (see
    // `apply_style_sheet` in parser/mod.cpp).
    //
    // Every call *adds* a stylesheet: a later sheet overrides an earlier one
    // for equal specificity (the `!important` and specificity rules of CSS are
    // applied by simplecss across the accumulated text, in order). Passing an
    // empty string clears every applied sheet and rebuilds the original tree.
    //
    // Returns false when the tree was not built from source text
    // (`from_xmltree`), or when re-parsing fails; the tree is unchanged then.
    bool apply_style_sheet(std::string_view css);

    // The stylesheets applied so far, in application order. Empty when none.
    const std::vector<std::string>& applied_style_sheets() const {
        return applied_style_sheets_;
    }

    // Port of tree/mod.rs Tree::node_by_id: returns a renderable node by ID
    // (nullptr when id is empty or not found).
    const Node* node_by_id(std::string_view id) const;

    // Port of tree/mod.rs Tree::collect_paint_servers: append all paint servers
    // used by the tree (deduplicated by pointer identity).
    void collect_paint_servers();

private:
    // The original SVG bytes and the options they were parsed with. Needed to
    // rebuild the tree for `apply_style_sheet`; empty for trees that were not
    // parsed from bytes. `shared_ptr` because `Options` is only forward-declared
    // here and because a copy is not cheap (font database, resolvers).
    std::string source_;
    std::shared_ptr<Options> source_options_;
    std::vector<std::string> applied_style_sheets_;
};

} // namespace usvg
