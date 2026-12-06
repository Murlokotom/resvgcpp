#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fontdb/src/lib.hpp"
#include "text/mod.hpp"
#include "tree/geom.hpp"
#include "tree/mod.hpp"

namespace usvg {

inline constexpr uint32_t DEFAULT_MAX_DEPTH = 1024;

struct Options;

/// An `xlink:href` resolver for `<image>` elements (port of
/// `parser/image.rs`'s `ImageHrefResolver`).
///
/// C++ deviation: Rust uses two boxed `Fn` trait objects. The C++ port uses
/// `std::function` with the same signatures; `nullptr` means "not set", and
/// the free functions `default_image_data_resolver` /
/// `default_image_string_resolver` (in `parser/image.hpp`) provide the Rust
/// defaults.
struct ImageHrefResolver {
    /// Called with mime, decoded data and parsing options (data URLs).
    std::function<std::optional<ImageKind>(const std::string&, std::shared_ptr<std::vector<uint8_t>>,
                                           const Options&)> resolve_data;
    /// Called with an arbitrary `xlink:href` string and parsing options.
    std::function<std::optional<ImageKind>(const std::string&, const Options&)> resolve_string;

    /// Port of `ImageHrefResolver::default()`.
    static ImageHrefResolver make_default();
};

/// The font database used by text layout.
///
/// This is `fontdb::Database` itself (`resvgcpp/fontdb`), which was
/// equivalence-verified against the pinned crate; `usvg` keeps it behind a
/// `shared_ptr` because Rust holds it in an `Arc` and `Options::fontdb_mut`
/// mirrors `Arc::make_mut`.
using FontDatabase = fontdb::Database;

struct Options {
    std::optional<std::filesystem::path> resources_dir;
    float dpi = 96.0f;
    std::string font_family = "Times New Roman";
    float font_size = 12.0f;
    std::vector<std::string> languages = {"en"};
    ShapeRendering shape_rendering = ShapeRendering::GeometricPrecision;
    TextRendering text_rendering = TextRendering::OptimizeLegibility;
    ImageRendering image_rendering = ImageRendering::OptimizeQuality;
    Size default_size = Size::from_wh(100.0f, 100.0f).value();
    /// CSS parsed before the document's own `<style>` elements, so internal
    /// rules win at equal specificity (the precedence `rsvg-convert` uses).
    /// Port of `Options::style_sheet`; the C API sets it with
    /// `resvg_options_set_stylesheet`. For restyling an already parsed tree see
    /// `Tree::apply_style_sheet`.
    std::optional<std::string> style_sheet;
    uint32_t max_depth = DEFAULT_MAX_DEPTH;
    ImageHrefResolver image_href_resolver = ImageHrefResolver::make_default();
    std::shared_ptr<FontDatabase> fontdb = std::make_shared<FontDatabase>();
    /// Port of `Options::font_resolver`.
    ///
    /// Rust holds a `FontResolver<'a>` with borrowed closures; the C++ port's
    /// `FontResolver` is self-contained, so the value is simply stored here.
    text::FontResolver font_resolver = text::FontResolver::make_default();

    std::filesystem::path get_abs_path(const std::filesystem::path& rel_path) const;
    /// Port of `Options::fontdb_mut` (`Arc::make_mut`): clone when shared.
    FontDatabase& fontdb_mut();
};

} // namespace usvg
