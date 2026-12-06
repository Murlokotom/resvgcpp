add_library(filtra_core
  src/lib.cpp
  src/rect.cpp
  src/color_space.cpp
  src/convolve_matrix.cpp
  src/turbulence.cpp
  src/lighting.cpp
  src/blur.cpp
)

target_include_directories(filtra_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/filtra_core/src>)
target_link_libraries(filtra_core PUBLIC filtra_types)

if(MSVC)
  target_compile_options(filtra_core PRIVATE /W4)
else()
  target_compile_options(filtra_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
