// Port of tiny-skia/src/path64/mod.rs

#pragma once

#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cassert>
#include "scalar.hpp"
#include "lib.hpp"

namespace tiny_skia::path64 {

inline constexpr double DBL_EPSILON_ERR = 2.2204460492503131e-16 * 4.0;
inline constexpr double FLT_EPSILON_HALF = (1.1920928955078125e-7 / 2.0);
inline constexpr double FLT_EPSILON_CUBED = (1.1920928955078125e-7 * 1.1920928955078125e-7 * 1.1920928955078125e-7);
inline constexpr double FLT_EPSILON_INVERSE = 1.0 / 1.1920928955078125e-7;

inline bool precisely_zero(double v) { return std::abs(v) < DBL_EPSILON_ERR; }
inline bool approximately_zero_or_more(double v) { return v > -2.2204460492503131e-16; }
inline bool approximately_one_or_less(double v) { return v < 1.0 + 2.2204460492503131e-16; }
inline bool approximately_zero(double v) { return std::abs(v) < 2.2204460492503131e-16; }
inline bool approximately_zero_inverse(double v) { return std::abs(v) > FLT_EPSILON_INVERSE; }
inline bool approximately_zero_cubed(double v) { return std::abs(v) < FLT_EPSILON_CUBED; }
inline bool approximately_zero_half(double v) { return std::abs(v) < FLT_EPSILON_HALF; }
inline bool approximately_zero_when_compared_to(double v, double other) { return v == 0.0 || std::abs(v) < std::abs(other * 1.1920928955078125e-7); }
inline bool approximately_equal(double a, double b) { return approximately_zero(a - b); }
inline bool approximately_equal_half(double a, double b) { return approximately_zero_half(a - b); }

inline bool almost_dequal_ulps(double a, double b) {
    if (std::abs(a) < static_cast<double>(tiny_skia_path::SCALAR_MAX) && std::abs(b) < static_cast<double>(tiny_skia_path::SCALAR_MAX)) {
        return tiny_skia_path::scalar::almost_dequal_ulps(static_cast<float>(a), static_cast<float>(b));
    }
    double maxab = std::max(std::abs(a), std::abs(b));
    return std::abs(a - b) / maxab < static_cast<double>(1.1920928955078125e-7f * 16.0f);
}

inline bool between(double v, double a, double b) { return (a - v) * (b - v) <= 0.0; }
inline double bound(double v, double min, double max) { return std::min(max, std::max(min, v)); }

double cube_root(double x);
inline double interp(double a, double b, double t) { return a + (b - a) * t; }

} // namespace tiny_skia::path64
