// Port of resvg/crates/c-api/lib.rs (C bindings analog for the C++ resvgcpp port).
//
// Mirrors the Rust c-api 1:1: same functions, same semantics, same defaults.
// The C header analog is test/cpp/resvg_c_api_test.hpp (resvg.h copy semantics);
// both C-API layers are exercised by test/cpp/resvg_c_api_cmp_test.cpp.
#pragma once

#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "parser/mod.hpp"
#include "parser/options.hpp"
#include "tree/mod.hpp"
#include "resvg/src/render.hpp"
#include "tiny-skia/src/pixmap.hpp"

// C ABI entry points. Names match the Rust c-api exports so the same test
// driver source can be linked against either the Rust static library
// (test/rust/capi-target/release/libresvg.a + rust-libs resvg.h) or the C++
// port below.
extern "C" {

// Port of resvg_error.
enum resvg_error {
    RESVG_OK = 0,
    RESVG_ERROR_NOT_AN_UTF8_STR,
    RESVG_ERROR_SVGZ_UNSUPPORTED,
    RESVG_ERROR_FILE_OPEN_FAILED,
    RESVG_ERROR_MALFORMED_GZIP,
    RESVG_ERROR_ELEMENTS_LIMIT_REACHED,
    RESVG_ERROR_INVALID_SIZE,
    RESVG_ERROR_PARSING_FAILED,
};

// Port of resvg_shape_rendering / resvg_text_rendering / resvg_image_rendering
// (order matches the Rust c-api enums; setters accept these values as ints).
enum resvg_shape_rendering {
    RESVG_SHAPE_RENDERING_OPTIMIZE_SPEED,
    RESVG_SHAPE_RENDERING_CRISP_EDGES,
    RESVG_SHAPE_RENDERING_GEOMETRIC_PRECISION,
};

enum resvg_text_rendering {
    RESVG_TEXT_RENDERING_OPTIMIZE_SPEED,
    RESVG_TEXT_RENDERING_OPTIMIZE_LEGIBILITY,
    RESVG_TEXT_RENDERING_GEOMETRIC_PRECISION,
};

enum resvg_image_rendering {
    RESVG_IMAGE_RENDERING_OPTIMIZE_QUALITY,
    RESVG_IMAGE_RENDERING_OPTIMIZE_SPEED,
};

// Port of resvg_rect.
struct resvg_rect {
    float x;
    float y;
    float width;
    float height;
};

// Port of resvg_size.
struct resvg_size {
    float width;
    float height;
};

// Port of resvg_transform.
struct resvg_transform {
    float a;
    float b;
    float c;
    float d;
    float e;
    float f;
};

// Port of resvg_transform_identity.
resvg_transform resvg_transform_identity(void);

// Port of resvg_init_log. No-op in the C++ port (logging is stdio-based).
void resvg_init_log(void);

// Port of resvg_options / resvg_options_create / resvg_options_destroy.
struct resvg_options;
resvg_options* resvg_options_create(void);
void resvg_options_destroy(resvg_options* opt);

void resvg_options_set_resources_dir(resvg_options* opt, const char* path);
void resvg_options_set_dpi(resvg_options* opt, float dpi);
void resvg_options_set_stylesheet(resvg_options* opt, const char* content);
void resvg_options_set_font_family(resvg_options* opt, const char* family);
void resvg_options_set_font_size(resvg_options* opt, float size);
void resvg_options_set_serif_family(resvg_options* opt, const char* family);
void resvg_options_set_sans_serif_family(resvg_options* opt, const char* family);
void resvg_options_set_cursive_family(resvg_options* opt, const char* family);
void resvg_options_set_fantasy_family(resvg_options* opt, const char* family);
void resvg_options_set_monospace_family(resvg_options* opt, const char* family);
void resvg_options_set_languages(resvg_options* opt, const char* languages);
void resvg_options_set_shape_rendering_mode(resvg_options* opt, resvg_shape_rendering mode);
void resvg_options_set_text_rendering_mode(resvg_options* opt, resvg_text_rendering mode);
void resvg_options_set_image_rendering_mode(resvg_options* opt, resvg_image_rendering mode);

// Font database APIs (port of the Rust c-api's `text`-feature surface).
void resvg_options_load_font_data(resvg_options* opt, const char* data, size_t len);
int32_t resvg_options_load_font_file(resvg_options* opt, const char* file_path);
void resvg_options_load_system_fonts(resvg_options* opt);

// Port of resvg_render_tree.
struct resvg_render_tree;

int32_t resvg_parse_tree_from_file(const char* file_path, const resvg_options* opt,
                                   resvg_render_tree** tree);
int32_t resvg_parse_tree_from_data(const char* data, size_t len, const resvg_options* opt,
                                   resvg_render_tree** tree);

bool resvg_is_image_empty(const resvg_render_tree* tree);
resvg_size resvg_get_image_size(const resvg_render_tree* tree);
bool resvg_get_object_bbox(const resvg_render_tree* tree, resvg_rect* bbox);
bool resvg_get_image_bbox(const resvg_render_tree* tree, resvg_rect* bbox);
bool resvg_node_exists(const resvg_render_tree* tree, const char* id);
bool resvg_get_node_transform(const resvg_render_tree* tree, const char* id,
                              resvg_transform* transform);
bool resvg_get_node_bbox(const resvg_render_tree* tree, const char* id, resvg_rect* bbox);
bool resvg_get_node_stroke_bbox(const resvg_render_tree* tree, const char* id, resvg_rect* bbox);
void resvg_tree_destroy(resvg_render_tree* tree);

int32_t resvg_tree_apply_stylesheet(resvg_render_tree* tree, const char* content);

void resvg_render(const resvg_render_tree* tree, resvg_transform transform,
                  uint32_t width, uint32_t height, char* pixmap);
bool resvg_render_node(const resvg_render_tree* tree, const char* id, resvg_transform transform,
                       uint32_t width, uint32_t height, char* pixmap);

} // extern "C"
