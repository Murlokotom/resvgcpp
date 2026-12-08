add_library(read-fonts
  src/font.cpp
  src/model/metrics.cpp
  src/model/glyph_metrics.cpp
  src/model/style.cpp
  src/tables/cbdt.cpp
  src/tables/cmap.cpp
  src/tables/gdef.cpp
  src/tables/glyf.cpp
  src/tables/glyf/outline/path.cpp
  src/tables/glyf/outline/load.cpp
)

target_include_directories(read-fonts PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/read-fonts/src>)

if(MSVC)
  target_compile_options(read-fonts PRIVATE /W4)
else()
  target_compile_options(read-fonts PRIVATE -Wall -Wextra -Wpedantic)
endif()
