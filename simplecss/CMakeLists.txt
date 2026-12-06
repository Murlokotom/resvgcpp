add_library(simplecss
  src/stream.cpp
  src/selector.cpp
  src/lib.cpp
)

target_include_directories(simplecss PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/simplecss/src>)

if(MSVC)
  target_compile_options(simplecss PRIVATE /W4)
else()
  target_compile_options(simplecss PRIVATE -Wall -Wextra -Wpedantic)
endif()
