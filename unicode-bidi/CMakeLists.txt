add_library(unicode-bidi
  src/char_data.cpp
  src/explicit.cpp
  src/implicit.cpp
  src/level.cpp
  src/lib.cpp
  src/prepare.cpp
)

target_include_directories(unicode-bidi PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/unicode-bidi/src>)

if(MSVC)
  target_compile_options(unicode-bidi PRIVATE /W4)
else()
  target_compile_options(unicode-bidi PRIVATE -Wall -Wextra -Wpedantic)
endif()
