// Port of resvg/crates/c-api/lib.rs (implementation).

#include "resvg/src/c_api.hpp"

#include <cstdio>

#include "resvg/src/lib.hpp"

extern "C" {

resvg_transform resvg_transform_identity(void) {
    return resvg_transform{1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
}

void resvg_init_log(void) {
    // Rust installs a stderr logger with max level Warn. The C++ port prints
    // warnings via fprintf where applicable; nothing to initialize.
}

struct resvg_options {
    usvg::Options options;
};

resvg_options* resvg_options_create(void) {
    return new resvg_options{};
}

static usvg::Options& cast_opt(resvg_options* opt) {
    return opt->options;
}

void resvg_options_destroy(resvg_options* opt) {
    delete opt;
}

static const usvg::Options& cast_opt_const(const resvg_options* opt) {
    return opt->options;
}

static bool cstr_to_str(const char* text, std::string_view& out) {
    if (!text) return false;
    out = text;
    return true;
}

void resvg_options_set_resources_dir(resvg_options* opt, const char* path) {
    if (!path) {
        cast_opt(opt).resources_dir = std::nullopt;
    } else {
        cast_opt(opt).resources_dir = std::filesystem::path(path);
    }
}

void resvg_options_set_dpi(resvg_options* opt, float dpi) {
    cast_opt(opt).dpi = dpi;
}

void resvg_options_set_stylesheet(resvg_options* opt, const char* content) {
    if (!content) {
        cast_opt(opt).style_sheet = std::nullopt;
    } else {
        cast_opt(opt).style_sheet = std::string(content);
    }
}

void resvg_options_set_font_family(resvg_options* opt, const char* family) {
    cast_opt(opt).font_family = family;
}

void resvg_options_set_font_size(resvg_options* opt, float size) {
    cast_opt(opt).font_size = size;
}

void resvg_options_set_serif_family(resvg_options* opt, const char* family) {
    if (!family) return;
    cast_opt(opt).fontdb_mut().set_serif_family(family);
}

void resvg_options_set_sans_serif_family(resvg_options* opt, const char* family) {
    if (!family) return;
    cast_opt(opt).fontdb_mut().set_sans_serif_family(family);
}

void resvg_options_set_cursive_family(resvg_options* opt, const char* family) {
    if (!family) return;
    cast_opt(opt).fontdb_mut().set_cursive_family(family);
}

void resvg_options_set_fantasy_family(resvg_options* opt, const char* family) {
    if (!family) return;
    cast_opt(opt).fontdb_mut().set_fantasy_family(family);
}

void resvg_options_set_monospace_family(resvg_options* opt, const char* family) {
    if (!family) return;
    cast_opt(opt).fontdb_mut().set_monospace_family(family);
}

void resvg_options_set_languages(resvg_options* opt, const char* languages) {
    if (!languages) {
        cast_opt(opt).languages.clear();
        return;
    }
    std::string_view sv;
    if (!cstr_to_str(languages, sv)) return;

    std::vector<std::string> out;
    size_t start = 0;
    while (start <= sv.size()) {
        size_t comma = sv.find(',', start);
        std::string_view lang = (comma == std::string_view::npos)
            ? sv.substr(start)
            : sv.substr(start, comma - start);
        // lang.trim() (Rust trims Unicode whitespace; ASCII trim is fine for lang tags)
        while (!lang.empty() && (lang.front() == ' ' || lang.front() == '\t')) lang.remove_prefix(1);
        while (!lang.empty() && (lang.back() == ' ' || lang.back() == '\t')) lang.remove_suffix(1);
        out.emplace_back(lang);
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    cast_opt(opt).languages = std::move(out);
}

void resvg_options_set_shape_rendering_mode(resvg_options* opt, resvg_shape_rendering mode) {
    switch (mode) {
        case RESVG_SHAPE_RENDERING_OPTIMIZE_SPEED: cast_opt(opt).shape_rendering = usvg::ShapeRendering::OptimizeSpeed; break;
        case RESVG_SHAPE_RENDERING_CRISP_EDGES: cast_opt(opt).shape_rendering = usvg::ShapeRendering::CrispEdges; break;
        case RESVG_SHAPE_RENDERING_GEOMETRIC_PRECISION: cast_opt(opt).shape_rendering = usvg::ShapeRendering::GeometricPrecision; break;
        default: return;
    }
}

void resvg_options_set_text_rendering_mode(resvg_options* opt, resvg_text_rendering mode) {
    switch (mode) {
        case RESVG_TEXT_RENDERING_OPTIMIZE_SPEED: cast_opt(opt).text_rendering = usvg::TextRendering::OptimizeSpeed; break;
        case RESVG_TEXT_RENDERING_OPTIMIZE_LEGIBILITY: cast_opt(opt).text_rendering = usvg::TextRendering::OptimizeLegibility; break;
        case RESVG_TEXT_RENDERING_GEOMETRIC_PRECISION: cast_opt(opt).text_rendering = usvg::TextRendering::GeometricPrecision; break;
        default: return;
    }
}

void resvg_options_set_image_rendering_mode(resvg_options* opt, resvg_image_rendering mode) {
    switch (mode) {
        case RESVG_IMAGE_RENDERING_OPTIMIZE_QUALITY: cast_opt(opt).image_rendering = usvg::ImageRendering::OptimizeQuality; break;
        case RESVG_IMAGE_RENDERING_OPTIMIZE_SPEED: cast_opt(opt).image_rendering = usvg::ImageRendering::OptimizeSpeed; break;
        default: return;
    }
}

void resvg_options_load_font_data(resvg_options* opt, const char* data, size_t len) {
    if (!data) return;
    std::vector<uint8_t> bytes(reinterpret_cast<const uint8_t*>(data),
                               reinterpret_cast<const uint8_t*>(data) + len);
    cast_opt(opt).fontdb_mut().load_font_data(std::move(bytes));
}

int32_t resvg_options_load_font_file(resvg_options* opt, const char* file_path) {
    if (!file_path) return RESVG_ERROR_NOT_AN_UTF8_STR;
    if (!cast_opt(opt).fontdb_mut().load_font_file(std::filesystem::path(file_path))) {
        return RESVG_ERROR_FILE_OPEN_FAILED;
    }
    return RESVG_OK;
}

void resvg_options_load_system_fonts(resvg_options* opt) {
    // Mirrors `fontdb::Database::load_system_fonts`, which only has an effect
    // with the `system-fonts` feature. The C++ port's harness loads explicit
    // font files instead, so this stays a no-op.
    (void)opt;
}

struct resvg_render_tree {
    usvg::Tree tree;
};

// Port of c-api/lib.rs convert_error. The C++ usvg port returns the error kind
// through an out-param (from_data/from_str return std::optional), so both the
// full Error and the bare ErrorKind are mapped.
[[maybe_unused]] static int32_t convert_error(const usvg::Error& e) {
    switch (e.kind) {
        case usvg::ErrorKind::NotAnUtf8Str: return RESVG_ERROR_NOT_AN_UTF8_STR;
        case usvg::ErrorKind::SvgzFeatureNotEnabled: return RESVG_ERROR_SVGZ_UNSUPPORTED;
        case usvg::ErrorKind::MalformedGZip: return RESVG_ERROR_MALFORMED_GZIP;
        case usvg::ErrorKind::ElementsLimitReached: return RESVG_ERROR_ELEMENTS_LIMIT_REACHED;
        case usvg::ErrorKind::InvalidSize: return RESVG_ERROR_INVALID_SIZE;
        case usvg::ErrorKind::ParsingFailed: return RESVG_ERROR_PARSING_FAILED;
    }
    return RESVG_ERROR_PARSING_FAILED;
}

[[maybe_unused]] static int32_t convert_error_kind(usvg::ErrorKind kind) {
    switch (kind) {
        case usvg::ErrorKind::NotAnUtf8Str: return RESVG_ERROR_NOT_AN_UTF8_STR;
        case usvg::ErrorKind::SvgzFeatureNotEnabled: return RESVG_ERROR_SVGZ_UNSUPPORTED;
        case usvg::ErrorKind::MalformedGZip: return RESVG_ERROR_MALFORMED_GZIP;
        case usvg::ErrorKind::ElementsLimitReached: return RESVG_ERROR_ELEMENTS_LIMIT_REACHED;
        case usvg::ErrorKind::InvalidSize: return RESVG_ERROR_INVALID_SIZE;
        case usvg::ErrorKind::ParsingFailed: return RESVG_ERROR_PARSING_FAILED;
    }
    return RESVG_ERROR_PARSING_FAILED;
}

int32_t resvg_parse_tree_from_file(const char* file_path, const resvg_options* opt,
                                   resvg_render_tree** tree) {
    std::string_view path_sv;
    if (!cstr_to_str(file_path, path_sv)) return RESVG_ERROR_NOT_AN_UTF8_STR;

    std::FILE* f = std::fopen(file_path, "rb");
    if (!f) return RESVG_ERROR_FILE_OPEN_FAILED;
    std::string file_data;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) file_data.append(buf, n);
    std::fclose(f);

    // Port of lib.rs resvg_parse_tree_from_file: usvg::Error kinds are mapped
    // via convert_error (NotAnUtf8Str -> 1, ParsingFailed -> 6, ...). The C++
    // parser reports the kind through the out-param.
    usvg::ErrorKind err_kind;
    auto utree = usvg::Tree::from_data(reinterpret_cast<const uint8_t*>(file_data.data()),
                                       file_data.size(), cast_opt_const(opt), &err_kind);
    if (!utree) return convert_error_kind(err_kind);

    *tree = new resvg_render_tree{std::move(*utree)};
    return RESVG_OK;
}

int32_t resvg_parse_tree_from_data(const char* data, size_t len, const resvg_options* opt,
                                   resvg_render_tree** tree) {
    usvg::ErrorKind err_kind;
    auto utree = usvg::Tree::from_data(reinterpret_cast<const uint8_t*>(data), len,
                                       cast_opt_const(opt), &err_kind);
    if (!utree) return convert_error_kind(err_kind);

    *tree = new resvg_render_tree{std::move(*utree)};
    return RESVG_OK;
}

bool resvg_is_image_empty(const resvg_render_tree* tree) {
    return !tree->tree.root->has_children();
}

resvg_size resvg_get_image_size(const resvg_render_tree* tree) {
    resvg_size s;
    s.width = tree->tree.size.width();
    s.height = tree->tree.size.height();
    return s;
}

bool resvg_get_object_bbox(const resvg_render_tree* tree, resvg_rect* bbox) {
    auto r = tree->tree.root->abs_bounding_box();
    if (!r) return false;
    auto nz = r->to_non_zero_rect();
    if (!nz) return false;
    *bbox = resvg_rect{nz->x(), nz->y(), nz->width(), nz->height()};
    return true;
}

bool resvg_get_image_bbox(const resvg_render_tree* tree, resvg_rect* bbox) {
    auto r = tree->tree.root->abs_layer_bounding_box();
    if (!r) return false;
    *bbox = resvg_rect{r->x(), r->y(), r->width(), r->height()};
    return true;
}

bool resvg_node_exists(const resvg_render_tree* tree, const char* id) {
    std::string_view sv;
    if (!cstr_to_str(id, sv)) return false;
    return tree->tree.node_by_id(sv) != nullptr;
}

bool resvg_get_node_transform(const resvg_render_tree* tree, const char* id,
                              resvg_transform* transform) {
    std::string_view sv;
    if (!cstr_to_str(id, sv)) return false;

    if (const usvg::Node* node = tree->tree.node_by_id(sv)) {
        auto abs_ts = node->abs_transform();
        *transform = resvg_transform{
            abs_ts.sx, abs_ts.ky, abs_ts.kx, abs_ts.sy, abs_ts.tx, abs_ts.ty,
        };
        return true;
    }
    return false;
}

static bool get_node_bbox(const resvg_render_tree* tree, const char* id, resvg_rect* bbox,
                          bool stroke) {
    std::string_view sv;
    if (!cstr_to_str(id, sv)) return false;
    if (sv.empty()) return false;

    const usvg::Node* node = tree->tree.node_by_id(sv);
    if (!node) return false;

    auto r = stroke ? usvg::Group::node_abs_stroke_bounding_box(*node)
                    : usvg::Group::node_abs_bounding_box(*node);
    if (!r) return false;

    *bbox = resvg_rect{r->x(), r->y(), r->width(), r->height()};
    return true;
}

bool resvg_get_node_bbox(const resvg_render_tree* tree, const char* id, resvg_rect* bbox) {
    return get_node_bbox(tree, id, bbox, false);
}

bool resvg_get_node_stroke_bbox(const resvg_render_tree* tree, const char* id, resvg_rect* bbox) {
    return get_node_bbox(tree, id, bbox, true);
}

void resvg_tree_destroy(resvg_render_tree* tree) {
    delete tree;
}

int32_t resvg_tree_apply_stylesheet(resvg_render_tree* tree, const char* content) {
    if (!tree || !content) return RESVG_OK;

    std::string_view css;
    if (!cstr_to_str(content, css)) return RESVG_OK;

    // Port of usvg's UTF-8 check for string inputs: the C API takes UTF-8, and
    // the parser would otherwise index into a byte sequence that is not valid.
    if (!usvg::is_valid_utf8(reinterpret_cast<const uint8_t*>(css.data()), css.size())) {
        return RESVG_ERROR_NOT_AN_UTF8_STR;
    }

    return tree->tree.apply_style_sheet(css) ? RESVG_OK : RESVG_ERROR_PARSING_FAILED;
}

static tiny_skia::Transform to_tiny_skia(const resvg_transform& t) {
    return tiny_skia::Transform::from_row(t.a, t.b, t.c, t.d, t.e, t.f);
}

void resvg_render(const resvg_render_tree* tree, resvg_transform transform,
                  uint32_t width, uint32_t height, char* pixmap) {
    size_t pixmap_len = static_cast<size_t>(width) * height * tiny_skia::BYTES_PER_PIXEL;
    auto pixmap_mut = tiny_skia::PixmapMut::from_bytes(reinterpret_cast<uint8_t*>(pixmap),
                                                       pixmap_len, width, height);
    if (!pixmap_mut) return; // Rust unwraps; a null/zero pixmap is a caller bug
    resvg::render(tree->tree, to_tiny_skia(transform), *pixmap_mut);
}

bool resvg_render_node(const resvg_render_tree* tree, const char* id, resvg_transform transform,
                       uint32_t width, uint32_t height, char* pixmap) {
    std::string_view sv;
    if (!cstr_to_str(id, sv)) return false;
    if (sv.empty()) return false;

    const usvg::Node* node = tree->tree.node_by_id(sv);
    if (!node) return false;

    size_t pixmap_len = static_cast<size_t>(width) * height * tiny_skia::BYTES_PER_PIXEL;
    auto pixmap_mut = tiny_skia::PixmapMut::from_bytes(reinterpret_cast<uint8_t*>(pixmap),
                                                       pixmap_len, width, height);
    if (!pixmap_mut) return false;

    return resvg::render_node(*node, to_tiny_skia(transform), *pixmap_mut);
}

} // extern "C"
