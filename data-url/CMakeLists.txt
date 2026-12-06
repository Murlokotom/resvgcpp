add_library(data_url
  src/lib.cpp
  src/mime.cpp
  src/forgiving_base64.cpp
)

target_include_directories(data_url PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/data-url/src>)

if(MSVC)
  target_compile_options(data_url PRIVATE /W4)
else()
  target_compile_options(data_url PRIVATE -Wall -Wextra -Wpedantic)
endif()
