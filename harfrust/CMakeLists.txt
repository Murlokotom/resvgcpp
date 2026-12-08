add_library(harfrust
  src/lib.cpp
  src/script.cpp
  src/feature.cpp
  src/ot/lookup/coverage.cpp
)

target_include_directories(harfrust PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/harfrust/src>)

# The Rust `harfrust` crate states "Matches HarfBuzz 15.2.0", and UCRT64 ships
# exactly HarfBuzz 15.2.0, so shaping is linked rather than reimplemented -- the
# same precedent as linking zlib for svgz.
find_package(PkgConfig REQUIRED)
pkg_check_modules(HARFBUZZ REQUIRED IMPORTED_TARGET harfbuzz)
target_link_libraries(harfrust PUBLIC PkgConfig::HARFBUZZ read-fonts)

if(MSVC)
  target_compile_options(harfrust PRIVATE /W4)
else()
  target_compile_options(harfrust PRIVATE -Wall -Wextra -Wpedantic)
endif()
