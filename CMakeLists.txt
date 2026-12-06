cmake_minimum_required(VERSION 3.20)

project(resvgcpp
  VERSION 0.1.0
  DESCRIPTION "C++20 port of resvg (SVG renderer) with its dependency stack"
  LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Position-independent code so the same objects can go into a shared library.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  # Rust never contracts `a + b * c` into an FMA implicitly; GCC does by default.
  # The explicit `std::fma` calls in the kernels still fuse.
  add_compile_options(-ffp-contract=off)
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------

# Needed by every module's INSTALL_INTERFACE generator expressions, which are
# evaluated when the target is created - not at install time.
include(GNUInstallDirs)

# BUILD_SHARED_LIBS is the standard CMake switch and governs the *internal*
# dependency libraries (tiny-skia, usvg, filtra, ...).
if(NOT DEFINED BUILD_SHARED_LIBS)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build shared libraries instead of static ones")
endif()

# The *public* library type is chosen separately so a static `resvgcpp` can be
# built on top of shared internals and vice versa.
set(RESVGCPP_LIBRARY_TYPE "STATIC" CACHE STRING
  "Type of the public resvgcpp library: STATIC, SHARED or MODULE")
set_property(CACHE RESVGCPP_LIBRARY_TYPE PROPERTY STRINGS STATIC SHARED MODULE)
if(NOT RESVGCPP_LIBRARY_TYPE MATCHES "^(STATIC|SHARED|MODULE)$")
  message(FATAL_ERROR
    "RESVGCPP_LIBRARY_TYPE must be STATIC, SHARED or MODULE (got '${RESVGCPP_LIBRARY_TYPE}')")
endif()

option(RESVGCPP_BUILD_TESTS "Build the C++ test programs and harnesses" ON)
option(RESVGCPP_INSTALL "Generate install rules for the library and headers" ON)

# ---------------------------------------------------------------------------
# Third-party / ported dependency libraries
# ---------------------------------------------------------------------------

add_subdirectory(third_party)
add_subdirectory(tiny-skia-path)
add_subdirectory(tiny-skia)
add_subdirectory(svgtypes)
add_subdirectory(roxmltree)
add_subdirectory(simplecss)
add_subdirectory(filtra_types)
add_subdirectory(filtra_core)
add_subdirectory(filtra_kernels)
add_subdirectory(filtra)
add_subdirectory(data-url)
add_subdirectory(imagesize)
add_subdirectory(fontdb)
add_subdirectory(read-fonts)
add_subdirectory(unicode-vo)
add_subdirectory(unicode-script)
add_subdirectory(unicode-bidi)
add_subdirectory(kurbo)
add_subdirectory(harfrust)
add_subdirectory(skrifa)
add_subdirectory(zune-jpeg)
add_subdirectory(usvg)

# ---------------------------------------------------------------------------
# The public library (crate `resvg`)
# ---------------------------------------------------------------------------

add_subdirectory(resvg)

# ---------------------------------------------------------------------------
# Public headers
# ---------------------------------------------------------------------------

# The port mirrors the Rust module layout, so every crate's `src/` tree is both
# its source and its header tree. Installing it at the same relative path is
# what keeps the `#include "<crate>/src/..."` and `../../` forms resolving after
# installation, and keeps same-named headers (`lib.hpp`, `path.hpp`, `mod.hpp`)
# from colliding.
if(RESVGCPP_INSTALL)
  include(GNUInstallDirs)

  install(FILES resvg/include/resvgcpp/resvg.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp)

  foreach(_dir
      tiny-skia-path tiny-skia svgtypes roxmltree simplecss filtra_types
      filtra_core filtra_kernels filtra data-url imagesize fontdb read-fonts
      unicode-vo unicode-script unicode-bidi kurbo harfrust skrifa zune-jpeg
      usvg resvg)
    # `<crate>/src/**.hpp` keeps the directory depth the sources expect.
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${_dir}/src/
      DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/${_dir}/src
      FILES_MATCHING PATTERN "*.hpp")
  endforeach()

  # third_party keeps stb_image.h at its root.
  install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/third_party/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/third_party
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

# The test tree lives next to this project in the porting workspace and pulls in
# the Rust reference builds, so it is not part of the public repository. The
# standalone build (`cmake -S resvgcpp -B build`) simply has no tests; the
# workspace build adds them from the top-level CMakeLists.txt.

# ---------------------------------------------------------------------------
# Install / export
# ---------------------------------------------------------------------------

if(RESVGCPP_INSTALL)
  include(CMakePackageConfigHelpers)

  # Every ported library is part of the SDK: the public target links them, so
  # they must be installed and exported together for the exported target to be
  # usable from a consumer project.
  get_property(_resvgcpp_all_targets DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    PROPERTY BUILDSYSTEM_TARGETS)

  foreach(_dir
      third_party tiny-skia-path tiny-skia svgtypes roxmltree simplecss
      filtra_types filtra_core filtra_kernels filtra data-url imagesize fontdb
      read-fonts unicode-vo unicode-script unicode-bidi kurbo harfrust skrifa
      zune-jpeg usvg resvg)
    get_property(_t DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${_dir}
      PROPERTY BUILDSYSTEM_TARGETS)
    list(APPEND _resvgcpp_all_targets ${_t})
  endforeach()
  list(REMOVE_DUPLICATES _resvgcpp_all_targets)

  # Only real libraries (skip interface/alias targets if any appear).
  foreach(_t ${_resvgcpp_all_targets})
    get_target_property(_type ${_t} TYPE)
    if(_type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|OBJECT_LIBRARY)$")
      install(TARGETS ${_t}
        EXPORT resvgcppTargets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    endif()
  endforeach()

  install(EXPORT resvgcppTargets
    FILE resvgcppTargets.cmake
    NAMESPACE resvgcpp::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/resvgcpp)

  configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/resvgcppConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/resvgcppConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/resvgcpp)

  write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/resvgcppConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)

  install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/resvgcppConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/resvgcppConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/resvgcpp)

  install(FILES README.md CHANGELOG.md MODULES.md STRUCTURE.md AGENTS.md
                LICENSE-MIT LICENSE-APACHE
    DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()
