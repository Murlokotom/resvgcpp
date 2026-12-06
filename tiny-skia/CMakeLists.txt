add_library(tiny-skia
  src/math.cpp
  src/fixed_point.cpp
  src/geom.cpp
  src/blend_mode.cpp
  src/color.cpp
  src/alpha_runs.cpp
  src/painter.cpp
  src/line_clipper.cpp
  src/edge.cpp
  src/path64/mod.cpp
  src/path64/quad64.cpp
  src/path64/cubic64.cpp
  src/path64/line_cubic_intersections.cpp
  src/path_geometry.cpp
  src/edge_builder.cpp
  src/edge_clipper.cpp
  src/pipeline/mod.cpp
  src/pipeline/highp.cpp
  src/pipeline/lowp.cpp
  src/pipeline/blitter.cpp
  src/shaders/mod.cpp
  src/shaders/pattern.cpp
  src/shaders/gradient.cpp
  src/shaders/linear_gradient.cpp
  src/shaders/radial_gradient.cpp
  src/shaders/sweep_gradient.cpp
  src/blitter.cpp
  src/scan/hairline.cpp
  src/scan/hairline_aa.cpp
  src/scan/path.cpp
  src/scan/path_aa.cpp
  src/scan/mod.cpp
  src/mask.cpp
  src/pixmap.cpp
  src/wide/i32x4_t.cpp
  src/wide/u32x4_t.cpp
  src/wide/f32x4_t.cpp
  src/wide/i32x8_t.cpp
  src/wide/u32x8_t.cpp
  src/wide/f32x8_t.cpp
  src/wide/u16x16_t.cpp
  src/wide/f32x16_t.cpp
  src/lib.cpp
)

target_include_directories(tiny-skia PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/tiny-skia/src>)
target_link_libraries(tiny-skia PUBLIC tiny-skia-path)

if(MSVC)
  target_compile_options(tiny-skia PRIVATE /W4)
else()
  target_compile_options(tiny-skia PRIVATE -Wall -Wextra -Wpedantic)
endif()
