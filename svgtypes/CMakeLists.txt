add_library(svgtypes
  src/error.cpp
  src/stream.cpp
  src/number.cpp
  src/length.cpp
  src/angle.cpp
  src/color.cpp
  src/colors.cpp
  src/viewbox.cpp
  src/aspect_ratio.cpp
  src/points.cpp
  src/paint_order.cpp
  src/funciri.cpp
  src/enable_background.cpp
  src/directional_position.cpp
  src/paint.cpp
  src/transform.cpp
  src/transform_origin.cpp
  src/font.cpp
  src/path.cpp
  src/filter_functions.cpp
)

target_include_directories(svgtypes PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/svgtypes/src>)

if(MSVC)
  target_compile_options(svgtypes PRIVATE /W4)
else()
  target_compile_options(svgtypes PRIVATE -Wall -Wextra -Wpedantic)
endif()
