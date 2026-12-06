add_library(filtra_types
  src/color.cpp
  src/filter.cpp
  src/filter_function.cpp
  src/primitive/mod.cpp
)

target_include_directories(filtra_types PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/filtra_types/src>)

if(MSVC)
  target_compile_options(filtra_types PRIVATE /W4)
else()
  target_compile_options(filtra_types PRIVATE -Wall -Wextra -Wpedantic)
endif()
