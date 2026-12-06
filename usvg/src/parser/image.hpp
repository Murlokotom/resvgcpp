// Port of usvg/src/parser/image.rs

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "parser/converter.hpp"
#include "parser/options.hpp"
#include "parser/svgtree/mod.hpp"
#include "tree/geom.hpp"
#include "tree/mod.hpp"

namespace usvg {
class Tree;
}

namespace usvg::parser::image {

/// Port of `ImageFormat` (private in Rust).
enum class ImageFormat { PNG, JPEG, GIF, WEBP, SVG };

/// Port of `ImageHrefResolver::default_data_resolver()`.
std::optional<ImageKind> default_data_resolver(const std::string& mime,
                                               std::shared_ptr<std::vector<uint8_t>> data,
                                               const Options& opts);

/// Port of `ImageHrefResolver::default_string_resolver()`.
std::optional<ImageKind> default_string_resolver(std::string_view href, const Options& opts);

/// Port of `image::convert`.
std::optional<std::monostate> convert(const svgtree::Node& node, const converter::State& state,
                                      converter::Cache& cache, Group& parent);

/// Port of `image::convert_inner`.
std::optional<std::monostate> convert_inner(ImageKind kind, const std::string& id, bool visible,
                                            ImageRendering rendering_mode, svgtypes::AspectRatio aspect,
                                            const tiny_skia_path::Size& actual_size,
                                            const tiny_skia_path::NonZeroRect& rect,
                                            converter::Cache& cache, Group& parent);

/// Port of `image::get_href_data`.
std::optional<ImageKind> get_href_data(std::string_view href, const converter::State& state);

/// Port of `image::get_image_file_format`.
std::optional<ImageFormat> get_image_file_format(const std::filesystem::path& path,
                                                 const std::vector<uint8_t>& data);

/// Port of `image::get_image_data_format`.
std::optional<ImageFormat> get_image_data_format(const std::vector<uint8_t>& data);

/// Port of `image::load_sub_svg`.
std::optional<ImageKind> load_sub_svg(const std::vector<uint8_t>& data, const Options& opt);

/// Port of `image::fit_view_box`.
tiny_skia_path::Size fit_view_box(const tiny_skia_path::Size& size,
                                  const tiny_skia_path::NonZeroRect& rect,
                                  const svgtypes::AspectRatio& aspect);

} // namespace usvg::parser::image
