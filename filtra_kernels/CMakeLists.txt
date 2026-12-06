add_library(filtra_kernels
  src/lib.cpp
  src/alpha.cpp
  src/arithmetic.cpp
  src/blend.cpp
  src/blur.cpp
  src/color_matrix.cpp
  src/color_space.cpp
  src/component_transfer.cpp
  src/composite.cpp
  src/convolve_matrix.cpp
  src/displacement_map.cpp
  src/flood.cpp
  src/lighting.cpp
  src/merge.cpp
  src/morphology.cpp
  src/offset.cpp
  src/pixmap.cpp
  src/simd.cpp
  src/tile.cpp
  src/turbulence.cpp
)

target_include_directories(filtra_kernels PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/filtra_kernels/src>)
target_link_libraries(filtra_kernels PUBLIC filtra_core filtra_types)

if(RESVGCPP_SIMD_AVX2)
  # Only this target needs the intrinsics and the wider ISA; the rest of the
  # port stays as portable as the consumer asked for.
  target_compile_definitions(filtra_kernels PRIVATE FILTRA_KERNELS_AVX2=1)
  if(MSVC)
    target_compile_options(filtra_kernels PRIVATE /arch:AVX2)
  else()
    target_compile_options(filtra_kernels PRIVATE -mavx2 -mfma)
  endif()
endif()

if(MSVC)
  target_compile_options(filtra_kernels PRIVATE /W4)
else()
  target_compile_options(filtra_kernels PRIVATE -Wall -Wextra -Wpedantic)
endif()
