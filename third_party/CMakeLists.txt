# Vendored stb_image (public domain / MIT) built as a static library.
#
# Rust resvg decodes raster <image> payloads with the `png`, `zune-jpeg` and
# `gif` crates. The C++ port uses stb_image as the codec (see
# resvgcpp/PORTING_PLAN.md: "use stb_image as analog of the Rust deps").
# It is a separate target so the single implementation TU is linked exactly
# once, no matter how many libraries consume it.
add_library(stb_image STATIC
  stb_image_impl.cpp
)

target_include_directories(stb_image PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/third_party>)
target_compile_features(stb_image PUBLIC cxx_std_20)

if(MSVC)
  # stb_image is third-party code; keep the global /W4 noise out of it.
  target_compile_options(stb_image PRIVATE /w)
else()
  target_compile_options(stb_image PRIVATE -w)
endif()
