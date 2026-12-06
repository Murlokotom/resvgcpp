add_library(zune-jpeg
  src/bitstream.cpp
  src/components.cpp
  src/decoder.cpp
  src/headers.cpp
  src/huffman.cpp
  src/mcu.cpp
  src/mcu_prog.cpp
  src/misc.cpp
  src/worker.cpp
  src/idct/scalar.cpp
  src/upsampler/scalar.cpp
  src/color_convert/scalar.cpp
)

target_include_directories(zune-jpeg PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/zune-jpeg/src>)

if(MSVC)
  target_compile_options(zune-jpeg PRIVATE /W4)
else()
  target_compile_options(zune-jpeg PRIVATE -Wall -Wextra -Wpedantic)
endif()
