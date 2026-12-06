add_library(unicode-vo
  src/lib.cpp
)

target_include_directories(unicode-vo PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/unicode-vo/src>)

if(MSVC)
  target_compile_options(unicode-vo PRIVATE /W4)
else()
  target_compile_options(unicode-vo PRIVATE -Wall -Wextra -Wpedantic)
endif()
