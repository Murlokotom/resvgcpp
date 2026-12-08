cmake_minimum_required(VERSION 3.20)

project(resvgcpp
  VERSION 0.51.0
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
  # `std::sqrt` is allowed to set errno, so GCC keeps a `sqrt`/`sqrtf` call
  # wherever the argument is not statically known to be non-negative, even
  # though `_mm_sqrt_ps` computes the same correctly-rounded value. The port
  # calls `std::sqrt` in tight per-pixel loops (highp's gamma stages, the
  # conical gradients, the lighting kernels), and this removed 112 such calls
  # from the released binary. It does not change any result: errno is not
  # consulted anywhere and the value is identical (checked over 800k inputs
  # including NaN, inf and denormals).
  #
  # Kept separate from -ffast-math: that would also allow reassociation and
  # would break the tolerance-0 parity, while this only drops the errno side
  # effect.
  add_compile_options(-fno-math-errno)
endif()

# ---------------------------------------------------------------------------
# Hand-written AVX2 kernels for filtra_kernels
# ---------------------------------------------------------------------------
#
# Independent of RESVGCPP_SIMD, which only chooses the code generation level.
# These are explicit intrinsics for the handful of places where GCC's own
# vectorisation of the scalar emulation is far from optimal (the float->RGBA8
# `pack`, float->int, `round` and `mul_q15`); see filtra_kernels/src/simd_avx2.hpp.
#
# OFF keeps the port fully portable: filtra_kernels stays a plain C++ scalar
# implementation that any compiler can build. Requires an x86-64 compiler.
option(RESVGCPP_SIMD_AVX2 "Use hand-written AVX2 kernels in filtra_kernels" OFF)

if(RESVGCPP_SIMD_AVX2)
  if(NOT (CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"))
    message(FATAL_ERROR
      "RESVGCPP_SIMD_AVX2 needs an x86-64 target (got '${CMAKE_SYSTEM_PROCESSOR}')")
  endif()

  if(MSVC)
    set(_resvgcpp_avx2_flags /arch:AVX2)
  else()
    set(_resvgcpp_avx2_flags -mavx2 -mfma)
  endif()

  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_FLAGS "${_resvgcpp_avx2_flags}")
  check_cxx_source_compiles("
    #include <immintrin.h>
    int main() {
      __m256i x = _mm256_set1_epi16(1);
      __m256i y = _mm256_mulhrs_epi16(x, x);
      return _mm256_extract_epi16(y, 0);
    }" RESVGCPP_AVX2_INTRINSICS_OK)
  unset(CMAKE_REQUIRED_FLAGS)

  if(NOT RESVGCPP_AVX2_INTRINSICS_OK)
    message(FATAL_ERROR
      "The compiler cannot build the AVX2 intrinsics with ${_resvgcpp_avx2_flags}")
  endif()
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

# The command-line tools are optional: a consumer that only links the library
# should not need zlib or an install step for them.
option(RESVGCPP_BUILD_TOOLS "Build the command-line tools (svg2png)" OFF)
option(RESVGCPP_INSTALL_TOOLS "Install the command-line tools" OFF)
if(RESVGCPP_INSTALL_TOOLS AND NOT RESVGCPP_BUILD_TOOLS)
  message(FATAL_ERROR "RESVGCPP_INSTALL_TOOLS needs RESVGCPP_BUILD_TOOLS=ON")
endif()

# ---------------------------------------------------------------------------
# Link-time optimisation
# ---------------------------------------------------------------------------
#
# The Rust reference is built as one crate with intra-crate ThinLTO, so every
# small helper the port keeps in a `.cpp` (the `scan` blitters, `AlphaRuns`,
# `PixmapRef::gather`, the highp stages) is still inlined there. Without LTO a
# C++ build pays a real call for each of them inside per-pixel loops: measured
# on the corpus it is worth 1.98x -> 1.66x over the render phase, and takes the
# share of cases within 2x from 71% to 86%.
#
# It is off by default because it changes every target (build time, archive
# layout) and a consumer may want a plain, inspectable build.
option(RESVGCPP_LTO "Enable interprocedural optimisation (LTO) for all targets" OFF)
if(RESVGCPP_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT _resvgcpp_ipo_ok OUTPUT _resvgcpp_ipo_msg LANGUAGES CXX)
  if(NOT _resvgcpp_ipo_ok)
    message(FATAL_ERROR "RESVGCPP_LTO=ON but the toolchain has no IPO support: ${_resvgcpp_ipo_msg}")
  endif()
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# ---------------------------------------------------------------------------
# SIMD level
# ---------------------------------------------------------------------------
#
# The Rust original selects its SIMD backend at run time (`fearless_simd`
# `dispatch!`): one binary runs everywhere and uses AVX2/SSE2/NEON depending on
# the CPU. This port has a single scalar backend, so the equivalent choice has to
# be made at build time.
#
# Without the wider ISA the port is functionally identical but several times
# slower, because the raster pipeline and the filter kernels are written as
# 16-lane loops that only a vectoriser can make fast (measured on the resvg
# corpus: AVX2 is 2.3x faster than the scalar build over the whole render phase,
# and takes the share of cases within 3x of Rust from 56% to 86%).
#
# NATIVE is the fastest but produces a binary that may fault on an older CPU.
# AVX2 targets every x86-64 chip since 2013. OFF is the portable default.
set(RESVGCPP_SIMD "OFF" CACHE STRING
  "x86-64 SIMD level for the ported kernels: OFF, AVX2 or NATIVE")
set_property(CACHE RESVGCPP_SIMD PROPERTY STRINGS OFF AVX2 NATIVE)

if(NOT RESVGCPP_SIMD MATCHES "^(OFF|AVX2|NATIVE)$")
  message(FATAL_ERROR
    "RESVGCPP_SIMD must be OFF, AVX2 or NATIVE (got '${RESVGCPP_SIMD}')")
endif()

if(NOT RESVGCPP_SIMD STREQUAL "OFF")
  if(MSVC)
    # MSVC spells these /arch:AVX2 and has no per-function native switch.
    if(RESVGCPP_SIMD STREQUAL "AVX2")
      add_compile_options(/arch:AVX2)
    else()
      message(WARNING
        "RESVGCPP_SIMD=NATIVE is not supported by MSVC; falling back to AVX2")
      add_compile_options(/arch:AVX2)
    endif()
  else()
    include(CheckCXXSourceCompiles)
    if(RESVGCPP_SIMD STREQUAL "AVX2")
      set(_resvgcpp_simd_flags -mavx2 -mfma -mbmi -mbmi2 -mpopcnt)
    else()
      set(_resvgcpp_simd_flags -march=native)
    endif()

    # Refuse to emit flags the compiler does not understand rather than fail
    # halfway through the build.
    set(CMAKE_REQUIRED_FLAGS "${_resvgcpp_simd_flags}")
    check_cxx_source_compiles("int main() { return 0; }" RESVGCPP_SIMD_FLAGS_OK)
    unset(CMAKE_REQUIRED_FLAGS)

    if(NOT RESVGCPP_SIMD_FLAGS_OK)
      message(FATAL_ERROR
        "The compiler rejects ${_resvgcpp_simd_flags}; use RESVGCPP_SIMD=OFF")
    endif()

    # These flags only enable instructions. `-ffp-contract=off` (set above)
    # keeps the results bit-identical to the scalar build, so the tolerance-0
    # parity with the reference renderer is preserved.
    add_compile_options(${_resvgcpp_simd_flags})
  endif()
endif()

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
# Command-line tools (optional)
# ---------------------------------------------------------------------------

if(RESVGCPP_BUILD_TOOLS)
  add_subdirectory(tools/svg2png)

  if(RESVGCPP_INSTALL_TOOLS)
    install(TARGETS resvgcpp-svg2png
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
endif()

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
