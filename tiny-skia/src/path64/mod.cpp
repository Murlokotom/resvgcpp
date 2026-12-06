#include "mod.hpp"
#include <bit>

namespace tiny_skia::path64 {

static inline double cbrt_5d(double d) {
    const uint32_t b1 = 715094163u;
    double t = 0.0;
    uint64_t bits = std::bit_cast<uint64_t>(d);
    uint32_t hi = static_cast<uint32_t>(bits >> 32);
    uint32_t lo = static_cast<uint32_t>(bits & 0xFFFFFFFFu);
    hi = hi / 3 + b1;
    uint64_t out = (static_cast<uint64_t>(hi) << 32) | lo;
    t = std::bit_cast<double>(out);
    return t;
}

static inline double cbrta_halleyd(double a, double r) {
    double a3 = a * a * a;
    return a * (a3 + r + r) / (a3 + a3 + r);
}

static inline double halley_cbrt3d(double d) {
    double a = cbrt_5d(d);
    a = cbrta_halleyd(a, d);
    a = cbrta_halleyd(a, d);
    return cbrta_halleyd(a, d);
}

double cube_root(double x) {
    if (approximately_zero_cubed(x)) return 0.0;
    double result = halley_cbrt3d(std::abs(x));
    return x < 0.0 ? -result : result;
}

} // namespace tiny_skia::path64

