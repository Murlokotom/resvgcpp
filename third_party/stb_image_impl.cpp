// Single translation unit that compiles the stb_image implementation.
//
// stb_image is a header-only decoder (public domain / MIT, see the header).
// The repository already vendors it for the C++ tests (test/cpp/stb_image.h);
// this TU gives the libraries one compiled copy so <image> raster payloads
// (PNG/JPEG/GIF) can be decoded without an external dependency.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#include "stb_image.h"
