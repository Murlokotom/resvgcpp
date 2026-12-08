# harfrust: text shaping
#
# Two interchangeable backends implement the same `harfrust::` API:
#
#   HARFBUZZ  the system HarfBuzz 15.2.0 that UCRT64 ships. The Rust `harfrust`
#             crate documents itself as "Matches HarfBuzz 15.2.0", so linking it
#             is behaviourally equivalent, the same precedent as linking zlib
#             for svgz.
#   PORTED    the in-tree C++ port of harfrust. Same API, no external
#             dependency; this is the long-term target and is being filled in
#             stage by stage.
#
# The switch is per-backend on purpose: a consumer that already links HarfBuzz
# should not have to rebuild it from a port, and a consumer that wants a single
# self-contained binary should not have to ship HarfBuzz.

set(RESVGCPP_HARFRUST "HARFBUZZ" CACHE STRING
  "Text shaping backend: HARFBUZZ (system library) or PORTED (in-tree port)")
set_property(CACHE RESVGCPP_HARFRUST PROPERTY STRINGS HARFBUZZ PORTED)

if(NOT RESVGCPP_HARFRUST MATCHES "^(HARFBUZZ|PORTED)$")
  message(FATAL_ERROR
    "RESVGCPP_HARFRUST must be HARFBUZZ or PORTED (got '${RESVGCPP_HARFRUST}')")
endif()

if(RESVGCPP_HARFRUST STREQUAL "PORTED")
  message(FATAL_ERROR
    "RESVGCPP_HARFRUST=PORTED is not usable yet: the shaping core is still being "
    "ported (the value types, buffer plumbing and the GSUB/GPOS table readers are "
    "done; the lookup implementations and shapers are not). Build with "
    "RESVGCPP_HARFRUST=HARFBUZZ, or see PORTING_STATUS.md for the current stage.")
endif()

# Sources shared by both backends: the value types (tag, script, direction,
# feature, language) and the layout table readers.
set(_harfrust_common_sources
  src/script.cpp
  src/feature.cpp
  src/ot/lookup/coverage.cpp
  src/ot/layout.cpp
  src/ot/mod.cpp
  src/ot/map.cpp
)

add_library(harfrust
  src/lib.cpp
  ${_harfrust_common_sources}
)

target_include_directories(harfrust PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/harfrust/src>)

# HarfBuzz supplies shaping in HARFBUZZ mode; `read-fonts` is needed either way
# for the table readers.
find_package(PkgConfig REQUIRED)
pkg_check_modules(HARFBUZZ REQUIRED IMPORTED_TARGET harfbuzz)
target_link_libraries(harfrust PUBLIC PkgConfig::HARFBUZZ read-fonts)

if(MSVC)
  target_compile_options(harfrust PRIVATE /W4)
else()
  target_compile_options(harfrust PRIVATE -Wall -Wextra -Wpedantic)
endif()
