add_library(roxmltree
  src/tokenizer.cpp
  src/parse.cpp
  src/lib.cpp
)

target_include_directories(roxmltree PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/roxmltree/src>)

if(MSVC)
  target_compile_options(roxmltree PRIVATE /W4)
else()
  target_compile_options(roxmltree PRIVATE -Wall -Wextra -Wpedantic)
endif()
