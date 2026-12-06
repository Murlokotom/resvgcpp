add_library(usvg
  src/text/cache.cpp
  src/text/layout.cpp
  src/text/flatten.cpp
  src/text/mod.cpp
  src/tree/geom.cpp
  src/tree/mod.cpp
  src/tree/filter.cpp
  src/tree/text.cpp
  src/parser/svgtree/names.cpp
  src/parser/svgtree/mod.cpp
  src/parser/svgtree/parse.cpp
  src/parser/svgtree/text.cpp
  src/parser/shapes.cpp
  src/parser/options.cpp
  src/parser/units.cpp
  src/parser/style.cpp
  src/parser/paint_server.cpp
  src/parser/marker.cpp
  src/parser/clippath.cpp
  src/parser/mask.cpp
  src/parser/filter.cpp
  src/parser/text.cpp
  src/parser/image.cpp
  src/parser/use_node.cpp
  src/parser/switch.cpp
  src/parser/converter.cpp
  src/parser/mod.cpp
)

target_include_directories(usvg PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/..>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../read-fonts/src>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../skrifa/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/usvg/src>)
target_link_libraries(usvg PUBLIC tiny-skia-path svgtypes filtra_types roxmltree simplecss data_url imagesize fontdb skrifa harfrust kurbo unicode-bidi unicode-script unicode-vo z)

if(MSVC)
  target_compile_options(usvg PRIVATE /W4)
else()
  target_compile_options(usvg PRIVATE -Wall -Wextra -Wpedantic)
endif()
