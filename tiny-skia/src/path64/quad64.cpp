#include "quad64.hpp"
#include <cmath>

namespace tiny_skia::path64::quad64 {

static size_t handle_zero(double b, double c, double s[3]) {
    if (approximately_zero(b)) {
        s[0] = 0.0;
        return (c == 0.0) ? 1 : 0;
    } else {
        s[0] = -c / b;
        return 1;
    }
}

size_t push_valid_ts(const double* s, size_t real_roots, double* t) {
    size_t found_roots = 0;
    for (size_t index = 0; index < real_roots; ++index) {
        double t_value = s[index];
        if (approximately_zero_or_more(t_value) && approximately_one_or_less(t_value)) {
            t_value = bound(t_value, 0.0, 1.0);
            bool dup = false;
            for (size_t idx2 = 0; idx2 < found_roots; ++idx2) {
                if (approximately_equal(t[idx2], t_value)) { dup = true; break; }
            }
            if (dup) continue;
            t[found_roots] = t_value;
            found_roots += 1;
        }
    }
    return found_roots;
}

size_t roots_real(double a, double b, double c, double s[3]) {
    if (a == 0.0) return handle_zero(b, c, s);

    double p = b / (2.0 * a);
    double q = c / a;
    if (approximately_zero(a) && (approximately_zero_inverse(p) || approximately_zero_inverse(q))) {
        return handle_zero(b, c, s);
    }

    double p2 = p * p;
    if (!almost_dequal_ulps(p2, q) && p2 < q) return 0;

    double sqrt_d = 0.0;
    if (p2 > q) sqrt_d = std::sqrt(p2 - q);

    s[0] = sqrt_d - p;
    s[1] = -sqrt_d - p;
    return 1 + (almost_dequal_ulps(s[0], s[1]) ? 0u : 1u);
}

size_t roots_valid_t(double a, double b, double c, double* t) {
    double s[3] = {0.0, 0.0, 0.0};
    size_t real_roots = roots_real(a, b, c, s);
    return push_valid_ts(s, real_roots, t);
}

} // namespace tiny_skia::path64::quad64

