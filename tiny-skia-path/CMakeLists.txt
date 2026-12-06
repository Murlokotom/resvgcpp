add_library(tiny-skia-path
  src/scalar.cpp
  src/floating_point.cpp
  src/f32x2_t.cpp
  src/f32x4_t.cpp
  src/rect.cpp
  src/size.cpp
  src/transform.cpp
  src/path.cpp
  src/path_builder.cpp
  src/path_geometry.cpp
  src/dash.cpp
  src/stroker.cpp
  src/lib.cpp
)

target_include_directories(tiny-skia-path PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/tiny-skia-path/src>)

if(MSVC)
  target_compile_options(tiny-skia-path PRIVATE /W4)
else()
  target_compile_options(tiny-skia-path PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(RESVGCPP_BUILD_TESTS "Build tests" ON)

if(RESVGCPP_BUILD_TESTS)
  enable_testing()

  add_executable(tiny-skia-path-stroker-tests tests/stroker_tests.cpp)
  target_link_libraries(tiny-skia-path-stroker-tests PRIVATE tiny-skia-path)
  add_test(NAME tiny-skia-path-stroker-tests COMMAND tiny-skia-path-stroker-tests)

  add_executable(tiny-skia-path-dash-tests tests/dash_tests.cpp)
  target_link_libraries(tiny-skia-path-dash-tests PRIVATE tiny-skia-path)
  add_test(NAME tiny-skia-path-dash-tests COMMAND tiny-skia-path-dash-tests)

  add_executable(tiny-skia-path-path-geometry-tests tests/path_geometry_tests.cpp)
  target_link_libraries(tiny-skia-path-path-geometry-tests PRIVATE tiny-skia-path)
  add_test(NAME tiny-skia-path-path-geometry-tests COMMAND tiny-skia-path-path-geometry-tests)
endif()
