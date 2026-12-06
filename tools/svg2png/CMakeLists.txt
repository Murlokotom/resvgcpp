add_executable(resvgcpp-svg2png main.cpp)

target_link_libraries(resvgcpp-svg2png PRIVATE resvgcpp)

# The stylesheet options need the restyling extension, which 0.3.0 added.
# Building this tool against an older resvgcpp fails at link time, which is the
# clear signal; there is no separate configure switch for it.

find_package(ZLIB REQUIRED)
target_link_libraries(resvgcpp-svg2png PRIVATE ZLIB::ZLIB)

if(MSVC)
  target_compile_options(resvgcpp-svg2png PRIVATE /W4)
else()
  target_compile_options(resvgcpp-svg2png PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(resvgcpp-svg2png PROPERTIES
  OUTPUT_NAME svg2png
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")