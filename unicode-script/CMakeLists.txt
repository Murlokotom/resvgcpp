add_library(unicode-script
  src/lib.cpp
)

target_include_directories(unicode-script PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/unicode-script/src>)

if(MSVC)
  target_compile_options(unicode-script PRIVATE /W4)
else()
  target_compile_options(unicode-script PRIVATE -Wall -Wextra -Wpedantic)
endif()
