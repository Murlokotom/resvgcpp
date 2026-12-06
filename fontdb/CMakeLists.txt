add_library(fontdb
  src/lib.cpp
  src/mmap.cpp
  src/ttf_parser/mod.cpp
  src/ttf_parser/name.cpp
  src/ttf_parser/os2.cpp
)

target_include_directories(fontdb PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/fontdb/src>)

if(MSVC)
  target_compile_options(fontdb PRIVATE /W4)
else()
  target_compile_options(fontdb PRIVATE -Wall -Wextra -Wpedantic)
endif()
