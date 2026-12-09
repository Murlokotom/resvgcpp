# harfrust: text shaping
#
# Two interchangeable backends implement the same `harfrust::` API:
#
#   HARFBUZZ  the system HarfBuzz 15.2.0 that UCRT64 ships. The Rust `harfrust`
#             crate documents itself as "Matches HarfBuzz 15.2.0", so linking it
#             is behaviourally equivalent, the same precedent as linking zlib
#             for svgz.
#   PORTED    the in-tree C++ port of harfrust. Same API, no external
#             dependency. It renders the whole corpus identically to the crate
#             except one combining-mark stress case (see PORTING_STATUS.md).
#
# The switch is per-backend on purpose: a consumer that already links HarfBuzz
# should not have to rebuild it from a port, and a consumer that wants a single
# self-contained binary should not have to ship HarfBuzz.
#
# Because both backends define the *same* `harfrust::` symbols (that is the
# point), they cannot live in one library. Two targets:
#
#   harfrust-ported   the in-tree port, always built, no HarfBuzz dependency
#   harfrust          the backend a consumer links, selected by the option
#
# The port's own tests link `harfrust-ported` directly, so they run whichever
# backend `harfrust` resolves to.

set(RESVGCPP_HARFRUST "HARFBUZZ" CACHE STRING
  "Text shaping backend: HARFBUZZ (system library) or PORTED (in-tree port)")
set_property(CACHE RESVGCPP_HARFRUST PROPERTY STRINGS HARFBUZZ PORTED)

if(NOT RESVGCPP_HARFRUST MATCHES "^(HARFBUZZ|PORTED)$")
  message(FATAL_ERROR
    "RESVGCPP_HARFRUST must be HARFBUZZ or PORTED (got '${RESVGCPP_HARFRUST}')")
endif()

# Both backends export the same `harfrust::` names, so the choice is a compile
# definition plus which sources and libraries go into the `harfrust` target.
if(RESVGCPP_HARFRUST STREQUAL "PORTED")
  message(STATUS "harfrust backend: PORTED (in-tree, no HarfBuzz)")
else()
  message(STATUS "harfrust backend: HARFBUZZ (system library)")
endif()

# ---------------------------------------------------------------------------
# The ported implementation
# ---------------------------------------------------------------------------

# Files mirroring the Rust crate's own layout. Everything here is the faithful
# port; `lib.cpp` (the HarfBuzz shim) is deliberately not part of it.
set(_harfrust_ported_sources
  src/script.cpp
  src/aat/common.cpp
  src/aat/kern.cpp
  src/aat/layout.cpp
  src/aat/kerx.cpp
  src/aat/morx.cpp
  src/aat/map.cpp
  src/aat/trak.cpp
  src/aat/mod.cpp
  src/language.cpp
  src/tag.cpp
  src/feature.cpp
  src/buffer.cpp
  src/unicode/mod.cpp
  src/ot/lookup/coverage.cpp
  src/ot/layout.cpp
  src/ot/mod.cpp
  src/ot/map.cpp
  src/ot/map_builder.cpp
  src/ot/data.cpp
  src/ot/apply.cpp
  src/ot/apply_context.cpp
  src/ot/passes.cpp
  src/ot/lookup/cache.cpp
  src/ot/lookup/mod.cpp
  src/ot/lookup/build.cpp
  src/ot/lookup/gsub.cpp
  src/ot/lookup/gpos.cpp
  src/ot/lookup/context.cpp
  src/ot/lookup/would_apply.cpp
  src/ot/gsub/mod.cpp
  src/ot/shaper/mod.cpp
  src/ot/shaper/hebrew.cpp
  src/ot/shaper/hangul.cpp
  src/ot/shaper/thai.cpp
  src/ot/shaper/indic_machine.cpp
  src/ot/shaper/indic.cpp
  src/ot/shaper/khmer.cpp
  src/ot/shaper/khmer_machine.cpp
  src/ot/shaper/myanmar.cpp
  src/ot/shaper/myanmar_machine.cpp
  src/ot/shaper/use.cpp
  src/ot/shaper/use_machine.cpp
  src/ot/shaper/use_table.cpp
  src/ot/shaper/vowel_constraints.cpp
  src/ot/shaper/indic_reorder.cpp
  src/ot/shaper/syllabic.cpp
  src/ot/shaper/arabic.cpp
  src/ot/shaper/arabic_fallback.cpp
  src/shaper_font.cpp
  src/normalize.cpp
  src/fallback.cpp
  src/plan.cpp
  src/planner.cpp
  src/shape.cpp
  src/font.cpp
  src/ot/gpos/mod.cpp
)

add_library(harfrust-ported STATIC ${_harfrust_ported_sources})

target_include_directories(harfrust-ported PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/harfrust/src>)

# The ported side needs the ported `read-fonts` for the table readers and
# nothing else: no HarfBuzz, by design.
target_link_libraries(harfrust-ported PUBLIC read-fonts)

# ---------------------------------------------------------------------------
# The backend a consumer links
# ---------------------------------------------------------------------------

# One target, two compositions. In PORTED mode it *is* the port: the same
# sources as `harfrust-ported`, with `RESVGCPP_HARFRUST_PORTED` set so `lib.hpp`
# presents the port's own types and no HarfBuzz is linked anywhere. In HARFBUZZ
# mode it is the shim over the system library.
if(RESVGCPP_HARFRUST STREQUAL "PORTED")
  add_library(harfrust ${_harfrust_ported_sources})
  target_compile_definitions(harfrust PUBLIC RESVGCPP_HARFRUST_PORTED)
else()
  add_library(harfrust src/lib.cpp)
endif()

target_include_directories(harfrust PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/harfrust/src>)

if(RESVGCPP_HARFRUST STREQUAL "PORTED")
  # No HarfBuzz: the port reads the tables itself.
  target_link_libraries(harfrust PUBLIC read-fonts)
else()
  # HarfBuzz supplies shaping; `read-fonts` is needed for the table readers the
  # shim shares with the port.
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(HARFBUZZ REQUIRED IMPORTED_TARGET harfbuzz)
  target_link_libraries(harfrust PUBLIC PkgConfig::HARFBUZZ read-fonts)
endif()

foreach(_target harfrust harfrust-ported)
  if(MSVC)
    target_compile_options(${_target} PRIVATE /W4)
  else()
    target_compile_options(${_target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endforeach()
