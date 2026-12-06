// Port of tiny-skia/src/path64/quad64.rs

#pragma once
#include <cstddef>
#include "mod.hpp"

namespace tiny_skia::path64::quad64 {

size_t push_valid_ts(const double* s, size_t real_roots, double* t);
size_t roots_valid_t(double a, double b, double c, double* t);
size_t roots_real(double a, double b, double c, double s[3]);

} // namespace tiny_skia::path64::quad64
