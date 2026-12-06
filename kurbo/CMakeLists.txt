add_library(kurbo
  src/lib.cpp
)

target_include_directories(kurbo PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/kurbo/src>)

if(MSVC)
  target_compile_options(kurbo PRIVATE /W4)
else()
  target_compile_options(kurbo PRIVATE -Wall -Wextra -Wpedantic)
endif()
