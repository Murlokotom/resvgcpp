add_library(imagesize
  src/lib.cpp
  src/util.cpp
  src/formats/mod.cpp
  src/formats/aesprite.cpp
  src/formats/astc.cpp
  src/formats/bmp.cpp
  src/formats/exr.cpp
  src/formats/farbfeld.cpp
  src/formats/gif.cpp
  src/formats/hdr.cpp
  src/formats/ico.cpp
  src/formats/ilbm.cpp
  src/formats/jpeg.cpp
  src/formats/jxl.cpp
  src/formats/ktx2.cpp
  src/formats/png.cpp
  src/formats/pnm.cpp
  src/formats/psd.cpp
  src/formats/qoi.cpp
  src/formats/tga.cpp
  src/formats/tiff.cpp
  src/formats/vtf.cpp
  src/formats/webp.cpp
  src/container/atc.cpp
  src/container/dds.cpp
  src/container/heif.cpp
  src/container/pkm.cpp
  src/container/pvrtc.cpp
)

target_include_directories(imagesize PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/imagesize/src>)

if(MSVC)
  target_compile_options(imagesize PRIVATE /W4)
else()
  target_compile_options(imagesize PRIVATE -Wall -Wextra -Wpedantic)
endif()
