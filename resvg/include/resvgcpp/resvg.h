// resvg C API - C++ port of rust-libs/resvg/crates/c-api/resvg.h
//
// This is a drop-in replacement for the upstream `resvg.h`: same types, same
// enum order, same function declarations. Include this header and link
// `resvgcpp` (or the `resvgcpp::resvgcpp` CMake target).
//
// The upstream header is pure C; this port keeps it C-compatible so it can be
// consumed from C, C++ and FFI without a shim. Only the version macros differ
// (they describe this port, not the Rust crate).
#ifndef RESVGCPP_RESVG_H
#define RESVGCPP_RESVG_H

#include <stdbool.h>
#include <stdint.h>

#define RESVG_MAJOR_VERSION 0
#define RESVG_MINOR_VERSION 1
#define RESVG_PATCH_VERSION 0
#define RESVG_VERSION "0.1.0"

#ifdef __cplusplus
extern "C" {
#endif

// List of possible errors.
typedef enum {
    RESVG_OK = 0,
    RESVG_ERROR_NOT_AN_UTF8_STR,
    RESVG_ERROR_SVGZ_UNSUPPORTED,
    RESVG_ERROR_FILE_OPEN_FAILED,
    RESVG_ERROR_MALFORMED_GZIP,
    RESVG_ERROR_ELEMENTS_LIMIT_REACHED,
    RESVG_ERROR_INVALID_SIZE,
    RESVG_ERROR_PARSING_FAILED,
} resvg_error;

// A shape/text/image rendering method.
typedef enum {
    RESVG_SHAPE_RENDERING_OPTIMIZE_SPEED,
    RESVG_SHAPE_RENDERING_CRISP_EDGES,
    RESVG_SHAPE_RENDERING_GEOMETRIC_PRECISION,
} resvg_shape_rendering;

typedef enum {
    RESVG_TEXT_RENDERING_OPTIMIZE_SPEED,
    RESVG_TEXT_RENDERING_OPTIMIZE_LEGIBILITY,
    RESVG_TEXT_RENDERING_GEOMETRIC_PRECISION,
} resvg_text_rendering;

typedef enum {
    RESVG_IMAGE_RENDERING_OPTIMIZE_QUALITY,
    RESVG_IMAGE_RENDERING_OPTIMIZE_SPEED,
} resvg_image_rendering;

// A rectangle.
typedef struct {
    float x;
    float y;
    float width;
    float height;
} resvg_rect;

// An affine transform.
typedef struct {
    float a;
    float b;
    float c;
    float d;
    float e;
    float f;
} resvg_transform;

typedef struct resvg_options resvg_options;
typedef struct resvg_render_tree resvg_render_tree;

resvg_options* resvg_options_create(void);
void resvg_options_destroy(resvg_options* opt);

void resvg_options_load_system_fonts(resvg_options* opt);
void resvg_options_load_font_file(resvg_options* opt, const char* file_path);
void resvg_options_load_font_data(resvg_options* opt, const char* data, uintptr_t len);
void resvg_options_set_font_family(resvg_options* opt, const char* family);
void resvg_options_set_font_size(resvg_options* opt, float size);
void resvg_options_set_dpi(resvg_options* opt, float dpi);
void resvg_options_set_resources_dir(resvg_options* opt, const char* path);
void resvg_options_set_shape_rendering_mode(resvg_options* opt, resvg_shape_rendering mode);
void resvg_options_set_text_rendering_mode(resvg_options* opt, resvg_text_rendering mode);
void resvg_options_set_image_rendering_mode(resvg_options* opt, resvg_image_rendering mode);
void resvg_options_set_languages(resvg_options* opt, const char* languages);

resvg_error resvg_parse_tree_from_data(const char* data, uintptr_t len,
                                       const resvg_options* opt,
                                       resvg_render_tree** tree);
resvg_error resvg_parse_tree_from_file(const char* file_path,
                                       const resvg_options* opt,
                                       resvg_render_tree** tree);
void resvg_render_tree_destroy(resvg_render_tree* tree);

const resvg_rect* resvg_render_tree_get_size(const resvg_render_tree* tree);
resvg_error resvg_render(const resvg_render_tree* tree, resvg_transform transform,
                         uint32_t width, uint32_t height, char* pixmap);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // RESVGCPP_RESVG_H
