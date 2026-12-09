# The public library: `resvgcpp` (crate `resvg`).
#
# Its type follows `RESVGCPP_LIBRARY_TYPE` (STATIC / SHARED / MODULE) while the
# internal dependency libraries follow `BUILD_SHARED_LIBS`, so either can be
# mixed. A SHARED build also exports the C API resolved from any language.

add_library(resvgcpp ${RESVGCPP_LIBRARY_TYPE}
  src/geom.cpp
  src/render.cpp
  src/path.cpp
  src/clip.cpp
  src/mask.cpp
  src/filter.cpp
  src/image.cpp
  src/c_api.cpp
)

add_library(resvgcpp::resvgcpp ALIAS resvgcpp)

set_target_properties(resvgcpp PROPERTIES
  OUTPUT_NAME resvgcpp
  # Keep the upstream crate's identity so consumers can check it.
  PROJECT_VERSION ${PROJECT_VERSION}
)

target_compile_features(resvgcpp PUBLIC cxx_std_20)

# Note: deliberately do NOT add resvg/src to the include path - usvg includes
# <path.hpp> (tiny-skia-path), and a resvg/src/path.hpp entry would shadow it.
target_include_directories(resvgcpp
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../..>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/resvg/src>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../zune-jpeg/src)

target_link_libraries(resvgcpp
  PUBLIC usvg tiny-skia filtra
  PRIVATE stb_image zune-jpeg)

# The library is C++ but exposes a C API. A consumer written in C still has to
# link the C++ runtime, so require it through the public interface instead of
# leaving every consumer to discover it.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_link_libraries(resvgcpp INTERFACE stdc++)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_link_libraries(resvgcpp INTERFACE c++)
endif()

if(MSVC)
  target_compile_options(resvgcpp PRIVATE /W4)
else()
  target_compile_options(resvgcpp PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Export only the C API (and the C++ entry points) from a shared build. On
# Windows an explicit .def-free approach needs __declspec(dllexport), which the
# C API adds via RESVGCPP_EXPORTS below; elsewhere the visibility preset hides
# everything that is not explicitly exported.
if(RESVGCPP_LIBRARY_TYPE STREQUAL "SHARED")
  target_compile_definitions(resvgcpp PRIVATE RESVGCPP_BUILDING_SHARED
                                              $<$<BOOL:${WIN32}>:RESVGCPP_EXPORTS>)
  target_compile_definitions(resvgcpp INTERFACE RESVGCPP_SHARED)
elseif(RESVGCPP_LIBRARY_TYPE STREQUAL "MODULE")
  target_compile_definitions(resvgcpp PRIVATE RESVGCPP_BUILDING_SHARED
                                              $<$<BOOL:${WIN32}>:RESVGCPP_EXPORTS>)
endif()
