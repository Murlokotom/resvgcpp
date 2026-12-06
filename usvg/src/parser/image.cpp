// Port of usvg/src/parser/image.rs

#include "parser/image.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "data-url/src/lib.hpp"
#include "imagesize/src/lib.hpp"

#include "parser/converter.hpp"
#include "parser/svgtree/names.hpp"
#include "parser/units.hpp"
#include "svgtypes/src/aspect_ratio.hpp"
#include "svgtypes/src/length.hpp"
#include "tiny-skia-path/src/path_builder.hpp"
#include "tiny-skia-path/src/rect.hpp"
#include "tiny-skia-path/src/size.hpp"
#include "tiny-skia-path/src/transform.hpp"
#include "tree/geom.hpp"
#include "tree/mod.hpp"

namespace usvg::parser::image {

namespace {

/// Port of `svgtree`'s `FromValue<Length>` used by `node.attribute::<Length>()`:
/// returns nullopt when the attribute is absent or unparsable.
std::optional<svgtypes::Length> attribute_length(const svgtree::Node& node, svgtree::AId aid) {
    auto v = node.attribute(aid);
    if (!v) return std::nullopt;
    auto l = svgtypes::length_from_str(*v);
    if (!l.is_ok()) return std::nullopt;
    return l.unwrap();
}

/// Port of `FromValue<AspectRatio>` applied to an attribute value.
std::optional<svgtypes::AspectRatio> parse_aspect_ratio(std::string_view v) {
    auto a = svgtypes::aspect_ratio_from_str(v);
    if (!a.is_ok()) return std::nullopt;
    return a.unwrap();
}

/// Port of `FromValue<ImageRendering>`.
std::optional<ImageRendering> parse_image_rendering(std::string_view v) {
    if (v == "auto" || v == "optimizeQuality") return ImageRendering::OptimizeQuality;
    if (v == "optimizeSpeed") return ImageRendering::OptimizeSpeed;
    if (v == "smooth") return ImageRendering::Smooth;
    if (v == "high-quality") return ImageRendering::HighQuality;
    if (v == "crisp-edges") return ImageRendering::CrispEdges;
    if (v == "pixelated") return ImageRendering::Pixelated;
    return std::nullopt;
}

/// Port of `FromValue<Visibility>`: Rust's `Visibility` enum with `Visible`
/// as the `Default` value.
std::optional<bool> parse_visibility(std::string_view v) {
    if (v == "visible") return true;
    if (v == "hidden" || v == "collapse") return false;
    return std::nullopt;
}

/// Port of converter.rs SvgNode::convert_user_length: a free function here
/// because the C++ svgtree::Node has no typed attribute accessors.
float node_convert_user_length(const svgtree::Node& node, svgtree::AId aid,
                               const converter::State& state, const svgtypes::Length& def) {
    auto attr = node.attribute(aid);
    if (!attr) return units::convert_user_length(def, node, aid, state);
    auto l = svgtypes::length_from_str(*attr);
    if (!l.is_ok()) return units::convert_user_length(def, node, aid, state);
    return units::convert_user_length(l.unwrap(), node, aid, state);
}

/// Reads a whole file; returns nullopt on any error (`std::fs::read`).
std::optional<std::vector<uint8_t>> read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>());
    if (file.bad()) return std::nullopt;
    return data;
}

/// Rust `Path::exists()` (any filesystem entry that resolves).
bool path_exists(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec) && !ec;
}

/// Rust `Path::extension().and_then(|e| e.to_str())` + `to_lowercase()`.
std::optional<std::string> path_extension_lowercase(const std::filesystem::path& path) {
    auto ext = path.extension();
    if (ext.empty()) return std::nullopt;
    std::string s = ext.string();
    if (s.size() > 1 && s[0] == '.' && ext == path.filename()) return std::nullopt;
    // std::filesystem::path::extension() includes the leading dot.
    if (!s.empty() && s[0] == '.') s.erase(0, 1);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

std::optional<ImageKind> default_data_resolver(const std::string& mime,
                                               std::shared_ptr<std::vector<uint8_t>> data,
                                               const Options& opts) {
    ImageKind kind;
    if (mime == "image/jpg" || mime == "image/jpeg") {
        kind.kind = ImageKindKind::JPEG;
        kind.data = std::move(data);
        return kind;
    }
    if (mime == "image/png") {
        kind.kind = ImageKindKind::PNG;
        kind.data = std::move(data);
        return kind;
    }
    if (mime == "image/gif") {
        kind.kind = ImageKindKind::GIF;
        kind.data = std::move(data);
        return kind;
    }
    if (mime == "image/webp") {
        kind.kind = ImageKindKind::WEBP;
        kind.data = std::move(data);
        return kind;
    }
    if (mime == "image/svg+xml") {
        return load_sub_svg(*data, opts);
    }
    if (mime == "text/plain") {
        switch (get_image_data_format(*data).value_or(ImageFormat::SVG)) {
            case ImageFormat::JPEG:
                kind.kind = ImageKindKind::JPEG;
                kind.data = std::move(data);
                return kind;
            case ImageFormat::PNG:
                kind.kind = ImageKindKind::PNG;
                kind.data = std::move(data);
                return kind;
            case ImageFormat::GIF:
                kind.kind = ImageKindKind::GIF;
                kind.data = std::move(data);
                return kind;
            case ImageFormat::WEBP:
                kind.kind = ImageKindKind::WEBP;
                kind.data = std::move(data);
                return kind;
            case ImageFormat::SVG:
                return load_sub_svg(*data, opts);
        }
    }
    return std::nullopt;
}

std::optional<ImageKind> default_string_resolver(std::string_view href, const Options& opts) {
    auto path = opts.get_abs_path(std::filesystem::path(std::string(href)));

    if (path_exists(path)) {
        auto data = read_file(path);
        if (!data) {
            // log::warn!("Failed to load '{}'. Skipped.", href);
            return std::nullopt;
        }

        switch (get_image_file_format(path, *data).value_or(ImageFormat::SVG)) {
            case ImageFormat::JPEG: {
                return ImageKind{ImageKindKind::JPEG,
                                 std::make_shared<std::vector<uint8_t>>(std::move(*data)), nullptr};
            }
            case ImageFormat::PNG: {
                return ImageKind{ImageKindKind::PNG,
                                 std::make_shared<std::vector<uint8_t>>(std::move(*data)), nullptr};
            }
            case ImageFormat::GIF: {
                return ImageKind{ImageKindKind::GIF,
                                 std::make_shared<std::vector<uint8_t>>(std::move(*data)), nullptr};
            }
            case ImageFormat::WEBP: {
                return ImageKind{ImageKindKind::WEBP,
                                 std::make_shared<std::vector<uint8_t>>(std::move(*data)), nullptr};
            }
            case ImageFormat::SVG:
                return load_sub_svg(*data, opts);
        }
    }

    // log::warn!("'{}' is not a path to an image.", href);
    return std::nullopt;
}

std::optional<std::monostate> convert(const svgtree::Node& node, const converter::State& state,
                                      converter::Cache& cache, Group& parent) {
    // Rust: `node.try_attribute(AId::Href)` — same lookup as `attribute` without
    // the parse-warning (Href is a plain string).
    auto href_r = node.attribute(svgtree::AId::Href);
    if (!href_r) {
        // log::warn!("Image lacks the 'xlink:href' attribute. Skipped.");
        return std::nullopt;
    }
    const std::string_view href = *href_r;

    auto kind = get_href_data(href, state);
    if (!kind) return std::nullopt;

    // Rust: `node.find_attribute(AId::Visibility).unwrap_or_default()`, where
    // `Visibility::default()` is `Visible`.
    bool visible = true;
    if (auto vis = node.find_attribute(svgtree::AId::Visibility)) {
        if (auto v = parse_visibility(*vis)) visible = *v;
    }

    // Rust: `node.find_attribute(AId::ImageRendering).unwrap_or(state.opt.image_rendering)`.
    ImageRendering rendering_mode = state.opt->image_rendering;
    if (auto r = node.find_attribute(svgtree::AId::ImageRendering)) {
        if (auto parsed = parse_image_rendering(*r)) rendering_mode = *parsed;
    }

    // Nodes generated by markers must not have an ID. Otherwise we would have duplicates.
    std::string id = state.inside_marker ? std::string() : std::string(node.element_id());

    auto actual_size = kind->actual_size();
    if (!actual_size) return std::nullopt;

    float x = node_convert_user_length(node, svgtree::AId::X, state, svgtypes::Length::zero());
    float y = node_convert_user_length(node, svgtree::AId::Y, state, svgtypes::Length::zero());
    float width = node_convert_user_length(
        node, svgtree::AId::Width, state,
        svgtypes::Length::new_number(static_cast<double>(actual_size->width())));
    float height = node_convert_user_length(
        node, svgtree::AId::Height, state,
        svgtypes::Length::new_number(static_cast<double>(actual_size->height())));

    bool has_width = attribute_length(node, svgtree::AId::Width).has_value();
    bool has_height = attribute_length(node, svgtree::AId::Height).has_value();
    if (has_width && !has_height) {
        // Only width was defined, so we need to scale height accordingly.
        height = actual_size->height() * (width / actual_size->width());
    } else if (!has_width && has_height) {
        // Only height was defined, so we need to scale width accordingly.
        width = actual_size->width() * (height / actual_size->height());
    }

    // Rust: `node.attribute(AId::PreserveAspectRatio).unwrap_or_default()`.
    svgtypes::AspectRatio aspect; // AspectRatio::default() == xMidYMid meet
    if (auto v = node.attribute(svgtree::AId::PreserveAspectRatio)) {
        if (auto a = parse_aspect_ratio(*v)) aspect = *a;
    }

    auto rect = tiny_skia_path::NonZeroRect::from_xywh(x, y, width, height);
    if (!rect) {
        // log::warn!("Image has an invalid size. Skipped.");
        return std::nullopt;
    }

    return convert_inner(*kind, id, visible, rendering_mode, aspect, *actual_size, *rect, cache,
                         parent);
}

std::optional<std::monostate> convert_inner(ImageKind kind, const std::string& id, bool visible,
                                            ImageRendering rendering_mode,
                                            svgtypes::AspectRatio aspect,
                                            const tiny_skia_path::Size& actual_size,
                                            const tiny_skia_path::NonZeroRect& rect,
                                            converter::Cache& cache, Group& parent) {
    auto aligned_size = fit_view_box(actual_size, rect, aspect);
    auto [aligned_x, aligned_y] =
        usvg::aligned_pos(aspect.align, rect.x(), rect.y(), rect.width() - aligned_size.width(),
                          rect.height() - aligned_size.height());
    auto view_box = tiny_skia_path::NonZeroRect::from_xywh(aligned_x, aligned_y,
                                                           aligned_size.width(),
                                                           aligned_size.height());
    if (!view_box) {
        // log::warn!("Image has an invalid size. Skipped.");
        return std::nullopt;
    }

    auto image_ts = tiny_skia_path::Transform::from_row(
        view_box->width() / actual_size.width(), 0.0f, 0.0f,
        view_box->height() / actual_size.height(), view_box->x(), view_box->y());

    auto abs_transform = parent.abs_transform.pre_concat(image_ts);
    auto abs_bounding_box = view_box->transform(parent.abs_transform);
    if (!abs_bounding_box) return std::nullopt;

    Group g = Group::empty();
    g.id = id;
    auto image = std::make_shared<Image>();
    image->id = std::string();
    image->visible = visible;
    image->size = actual_size;
    image->rendering_mode = rendering_mode;
    image->kind = std::move(kind);
    image->abs_transform = abs_transform;
    image->abs_bounding_box = *abs_bounding_box;
    g.children.push_back(Node{std::shared_ptr<Image>(std::move(image))});
    g.transform = image_ts;
    g.abs_transform = abs_transform;

    if (aspect.slice) {
        // Image slice acts like a rectangular clip.
        auto path_data = std::make_shared<tiny_skia_path::Path>(
            tiny_skia_path::PathBuilder::from_rect(rect.to_rect()));
        auto path = std::make_shared<Path>(Path::new_simple(path_data));
        path->fill = Fill{}; // `Some(crate::Fill::default())`

        auto clip = std::make_shared<ClipPath>(ClipPath::empty(cache.gen_clip_path_id()));
        clip->root->children.push_back(Node{std::shared_ptr<Path>(path)});

        // Clip path should not be affected by the image viewbox transform.
        // The final structure should look like:
        // <g clip-path="url(#clipPath1)">
        //     <g transform="matrix(1 0 0 1 10 20)">
        //         <image/>
        //     </g>
        // </g>

        Group g2 = Group::empty();
        std::swap(g.id, g2.id);
        g2.abs_transform = parent.abs_transform;
        g2.clip_path = clip;
        g2.children.push_back(Node{std::make_shared<Group>(std::move(g))});

        // With `slice`, the image is scaled to *cover* the viewport and the
        // overflow is cut away by the rectangular clip above. The bounding box
        // of the element is therefore its `rect` (the viewport), not the larger
        // scaled-to-cover image that the children's bounding boxes would give.
        // Without this correction an `objectBoundingBox` clip/mask/filter
        // applied to the `<image>` would be resolved against the oversized
        // image. See https://github.com/linebender/resvg/issues/1034
        auto bbox = rect.to_rect();
        GroupBoundingBoxes bounding_boxes;
        bounding_boxes.bounding_box = bbox;
        bounding_boxes.bounding_box_computed = true;
        bounding_boxes.stroke_bounding_box = bbox;
        bounding_boxes.stroke_bounding_box_computed = true;
        if (auto abs = bbox.transform(g2.abs_transform)) {
            bounding_boxes.abs_bounding_box = *abs;
            bounding_boxes.abs_bounding_box_computed = true;
            bounding_boxes.abs_stroke_bounding_box = *abs;
            bounding_boxes.abs_stroke_bounding_box_computed = true;
        }
        g2.bounding_boxes = std::move(bounding_boxes);

        parent.children.push_back(Node{std::make_shared<Group>(std::move(g2))});
    } else {
        parent.children.push_back(Node{std::make_shared<Group>(std::move(g))});
    }

    return std::monostate{};
}

std::optional<ImageKind> get_href_data(std::string_view href, const converter::State& state) {
    auto url = data_url::DataUrl::process(href);
    if (url) {
        auto decoded = url->decode_to_vec();
        if (!decoded) return std::nullopt;
        auto& [data, _fragment] = *decoded;

        std::string mime = std::string(url->mime_type_get().type_) + "/" +
                           std::string(url->mime_type_get().subtype);

        return (state.opt->image_href_resolver.resolve_data)(
            mime, std::make_shared<std::vector<uint8_t>>(std::move(data)), *state.opt);
    }

    // Rust always has a string resolver; `From_data_nested` installs one that
    // returns `None`. Guard against a null `std::function` anyway.
    if (!state.opt->image_href_resolver.resolve_string) return std::nullopt;
    return (state.opt->image_href_resolver.resolve_string)(std::string(href), *state.opt);
}

std::optional<ImageFormat> get_image_file_format(const std::filesystem::path& path,
                                                 const std::vector<uint8_t>& data) {
    auto ext = path_extension_lowercase(path);
    if (!ext) return std::nullopt;
    if (*ext == "svg" || *ext == "svgz") return ImageFormat::SVG;
    return get_image_data_format(data);
}

std::optional<ImageFormat> get_image_data_format(const std::vector<uint8_t>& data) {
    auto t = imagesize::image_type(std::span<const uint8_t>(data.data(), data.size()));
    if (!t) return std::nullopt;
    switch (t->kind) {
        case imagesize::ImageType::Kind::Gif: return ImageFormat::GIF;
        case imagesize::ImageType::Kind::Jpeg: return ImageFormat::JPEG;
        case imagesize::ImageType::Kind::Png: return ImageFormat::PNG;
        case imagesize::ImageType::Kind::Webp: return ImageFormat::WEBP;
        default: return std::nullopt;
    }
}

std::optional<ImageKind> load_sub_svg(const std::vector<uint8_t>& data, const Options& opt) {
    auto tree = Tree::from_data_nested(data.data(), data.size(), opt);
    if (tree) {
        ImageKind kind;
        kind.kind = ImageKindKind::SVG;
        kind.svg = std::make_shared<Tree>(std::move(*tree));
        return kind;
    }

    // log::warn!("Failed to load nested SVG image.");
    return std::nullopt;
}

tiny_skia_path::Size fit_view_box(const tiny_skia_path::Size& size,
                                  const tiny_skia_path::NonZeroRect& rect,
                                  const svgtypes::AspectRatio& aspect) {
    auto s = rect.size();

    if (aspect.align == svgtypes::Align::None) {
        return s;
    } else if (aspect.slice) {
        return size.expand_to(s);
    } else {
        return size.scale_to(s);
    }
}

} // namespace usvg::parser::image
