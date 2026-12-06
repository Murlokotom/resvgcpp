add_library(skrifa
  src/charmap.cpp
  src/outline.cpp
)

target_include_directories(skrifa PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/skrifa/src>)

target_link_libraries(skrifa PUBLIC read-fonts)

if(MSVC)
  target_compile_options(skrifa PRIVATE /W4)
else()
  target_compile_options(skrifa PRIVATE -Wall -Wextra -Wpedantic)
endif()
