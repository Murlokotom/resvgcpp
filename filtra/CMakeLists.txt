add_library(filtra
  src/lib.cpp
  src/plan/mod.cpp
  src/plan/buffers.cpp
  src/cpu/mod.cpp
  src/cpu/pixmap.cpp
  src/cpu/executor.cpp
)

target_include_directories(filtra PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/filtra/src>)
target_link_libraries(filtra PUBLIC filtra_core filtra_kernels filtra_types)

if(MSVC)
  target_compile_options(filtra PRIVATE /W4)
else()
  target_compile_options(filtra PRIVATE -Wall -Wextra -Wpedantic)
endif()
