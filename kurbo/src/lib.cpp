// Port of kurbo-0.13.1 (the slice usvg's text-on-path code uses).
//
// Fidelity note: `arclen` and `subsegment` match Rust bit for bit, but
// `inv_arclen` can differ in the last 1-2 ULP on a minority of inputs (4 of the
// 30 cases in `test/cpp/kurbo_dump.cpp`), because the ITP iteration rescales
// `epsilon` by `1u64 << nmax` and reshapes the bracket differently depending on
// the compiler's `log2`/`ceil` rounding. The resulting positions differ by
// ~1e-16 relative, far below a device pixel; the text-on-path corpus is the
// real check.
#include "lib.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <type_traits>

namespace kurbo {

namespace {

/// Port of `GAUSS_LEGENDRE_COEFFS_8`.
constexpr std::pair<double, double> GAUSS_8[] = {
    {0.3626837833783620, -0.1834346424956498}, {0.3626837833783620, 0.1834346424956498},
    {0.3137066458778873, -0.5255324099163290}, {0.3137066458778873, 0.5255324099163290},
    {0.2223810344533745, -0.7966664774136267}, {0.2223810344533745, 0.7966664774136267},
    {0.1012285362903763, -0.9602898564975363}, {0.1012285362903763, 0.9602898564975363},
};

/// Port of `GAUSS_LEGENDRE_COEFFS_8_HALF`.
constexpr std::pair<double, double> GAUSS_8_HALF[] = {
    {0.3626837833783620, 0.1834346424956498}, {0.3137066458778873, 0.5255324099163290},
    {0.2223810344533745, 0.7966664774136267}, {0.1012285362903763, 0.9602898564975363},
};

/// Port of `GAUSS_LEGENDRE_COEFFS_16_HALF`.
constexpr std::pair<double, double> GAUSS_16_HALF[] = {
    {0.1894506104550685, 0.0950125098376374}, {0.1826034150449236, 0.2816035507792589},
    {0.1691565193950025, 0.4580167776572274}, {0.1495959888165767, 0.6178762444026438},
    {0.1246289712555339, 0.7554044083550030}, {0.0951585116824928, 0.8656312023878318},
    {0.0622535239386479, 0.9445750230732326}, {0.0271524594117541, 0.9894009349916499},
};

/// Port of `GAUSS_LEGENDRE_COEFFS_24_HALF`.
constexpr std::pair<double, double> GAUSS_24_HALF[] = {
    {0.1279381953467522, 0.0640568928626056}, {0.1258374563468283, 0.1911188674736163},
    {0.1216704729278034, 0.3150426796961634}, {0.1155056680537256, 0.4337935076260451},
    {0.1074442701159656, 0.5454214713888396}, {0.0976186521041139, 0.6480936519369755},
    {0.0861901615319533, 0.7401241915785544}, {0.0733464814110803, 0.8200019859739029},
    {0.0592985849154368, 0.8864155270044011}, {0.0442774388174198, 0.9382745520027328},
    {0.0285313886289337, 0.9747285559713095}, {0.0123412297999872, 0.9951872199970213},
};

/// Port of `arclen_quadrature_core`.
double arclen_quadrature_core(const std::pair<double, double>* coeffs, size_t count, Vec2 dm,
                              Vec2 dm1, Vec2 dm2) {
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const double wi = coeffs[i].first;
        const double xi = coeffs[i].second;
        const Vec2 d = dm + dm2 * (xi * xi);
        const double dpx = (d + dm1 * xi).hypot();
        const double dmx = (d - dm1 * xi).hypot();
        sum += (std::sqrt(2.25) * wi) * (dpx + dmx);
    }
    return sum;
}

/// Port of `arclen_rec`.
double arclen_rec(const CubicBez& c, double accuracy, size_t depth) {
    const Vec2 d03 = c.p3 - c.p0;
    const Vec2 d01 = c.p1 - c.p0;
    const Vec2 d12 = c.p2 - c.p1;
    const Vec2 d23 = c.p3 - c.p2;
    const double lp_lc = d01.hypot() + d12.hypot() + d23.hypot() - d03.hypot();
    const Vec2 dd1 = d12 - d01;
    const Vec2 dd2 = d23 - d12;
    // First derivative at the midpoint, without the factor of 3.
    const Vec2 dm = (d01 + d23) * 0.25 + d12 * 0.5;
    const Vec2 dm1 = (dd2 + dd1) * 0.5;
    const Vec2 dm2 = (dd2 - dd1) * 0.25;

    double est = 0.0;
    for (const auto& [wi, xi] : GAUSS_8) {
        const Vec2 d = dm + dm1 * xi + dm2 * (xi * xi);
        const Vec2 dd = dm1 + dm2 * (2.0 * xi);
        est += wi * (dd.hypot2() / d.hypot2());
    }
    // Rust's `f64::powi` is exponentiation by squaring, not `libm::pow`; the two
    // differ in the last bits, and this error estimate decides which quadrature
    // branch runs, so the port has to reproduce `powi` exactly.
    const double est2 = est * est;
    const double est3 = est2 * est;
    const double est4 = est2 * est2;
    const double est6 = est4 * est2;
    const double est8 = est4 * est4;
    const double est9 = est8 * est;

    // `f64::min(a, b)` returns the *other* argument when one of them is NaN,
    // while `std::min` propagates NaN. For a degenerate curve (all control
    // points equal) `est` is NaN, so `std::min` produced a NaN error estimate,
    // every `error < accuracy` test was false, and the recursion ran to
    // `depth >= 20` - roughly a million quadratures, 83 ms per call, to compute
    // a length of zero. Rust returns 0 there and stops at once.
    auto rust_min = [](double a, double b) {
        if (std::isnan(a)) return b;
        if (std::isnan(b)) return a;
        return b < a ? b : a;
    };

    const double est_gauss8_error = rust_min(est3 * 2.5e-6, 3e-2) * lp_lc;
    if (est_gauss8_error < accuracy) {
        return arclen_quadrature_core(GAUSS_8_HALF, std::size(GAUSS_8_HALF), dm, dm1, dm2);
    }
    const double est_gauss16_error = rust_min(est6 * 1.5e-11, 9e-3) * lp_lc;
    if (est_gauss16_error < accuracy) {
        return arclen_quadrature_core(GAUSS_16_HALF, std::size(GAUSS_16_HALF), dm, dm1, dm2);
    }
    const double est_gauss24_error = rust_min(est9 * 3.5e-16, 3.5e-3) * lp_lc;
    if (est_gauss24_error < accuracy || depth >= 20) {
        return arclen_quadrature_core(GAUSS_24_HALF, std::size(GAUSS_24_HALF), dm, dm1, dm2);
    }
    const auto [c0, c1] = c.subdivide();
    return arclen_rec(c0, accuracy * 0.5, depth + 1) +
           arclen_rec(c1, accuracy * 0.5, depth + 1);
}

} // namespace

Line QuadBez::deriv() const {
    // `Line::new((2 (p1 - p0)).to_point(), (2 (p2 - p1)).to_point())`
    return Line::new_(((p1 - p0) * 2.0).to_point(), ((p2 - p1) * 2.0).to_point());
}

Vec2 QuadBez::deriv_at(double t) const {
    // `d.eval(t).to_vec2()` where `d` IS this `QuadBez`: in `CubicBez::subsegment`
    // the value called `d` is `CubicBez::deriv()`, a `QuadBez` of vectors, and
    // `d.eval(t)` is that quadratic evaluated at `t`. This helper is named
    // `deriv_at` only because it is applied to a derivative quadratic; it must
    // run the quadratic formula, not a line lerp.
    return eval(t).to_vec2();
}

std::pair<CubicBez, CubicBez> CubicBez::subdivide() const {
    const Point pm = eval(0.5);
    return {
        CubicBez::new_(p0, p0.midpoint(p1),
                       ((p0.to_vec2() + p1.to_vec2() * 2.0 + p2.to_vec2()) * 0.25).to_point(), pm),
        CubicBez::new_(pm,
                       ((p1.to_vec2() + p2.to_vec2() * 2.0 + p3.to_vec2()) * 0.25).to_point(),
                       p2.midpoint(p3), p3),
    };
}

CubicBez CubicBez::subsegment(double t0, double t1) const {
    // Port of `CubicBez::subsegment`, with kurbo's operand order:
    //   p0 = eval(t0); p3 = eval(t1);
    //   d = deriv(); scale = (t1 - t0) * (1/3);
    //   p1 = p0 + scale * d.eval(t0).to_vec2();
    //   p2 = p3 - scale * d.eval(t1).to_vec2();
    // Note `scale * vec` (not `vec * scale`) and that the derivative is taken as
    // a `Line` of vectors.
    const Point q0 = eval(t0);
    const Point q3 = eval(t1);
    const QuadBez d = deriv();
    const double scale = (t1 - t0) * (1.0 / 3.0);
    const Point q1 = q0 + d.deriv_at(t0) * scale;
    const Point q2 = q3 - d.deriv_at(t1) * scale;
    return CubicBez::new_(q0, q1, q2, q3);
}

double CubicBez::arclen(double accuracy) const { return arclen_rec(*this, accuracy, 0); }

namespace {

/// Context for the `inv_arclen` root function.
struct InvArcCtx {
    const CubicBez* curve;
    double accuracy;
    double total_arclen;
    double* t_last;
    double* arclen_last;
    double target;
};

} // namespace

double CubicBez::inv_arclen(double arclen_target, double accuracy) const {
    if (arclen_target <= 0.0) return 0.0;
    const double total_arclen = arclen(accuracy);
    if (arclen_target >= total_arclen) return 1.0;

    double t_last = 0.0;
    double arclen_last = 0.0;
    const double epsilon = accuracy / total_arclen;
    const double n = 1.0 - std::min(std::ceil(std::log2(epsilon)), 0.0);
    const double inner_accuracy = accuracy / n;

    InvArcCtx ctx{this, inner_accuracy, total_arclen, &t_last, &arclen_last, arclen_target};
    auto f = [](double t, void* raw) {
        auto* c = static_cast<InvArcCtx*>(raw);
        // `(range, dir)` as kurbo builds it, then call `subsegment(range)`.
        double range_start;
        double range_end;
        double dir;
        if (t > *c->t_last) {
            range_start = *c->t_last;
            range_end = t;
            dir = 1.0;
        } else {
            range_start = t;
            range_end = *c->t_last;
            dir = -1.0;
        }
        const double arc =
            c->curve->subsegment(range_start, range_end).arclen(c->accuracy);
        // `arclen_last += arc * dir` then `t_last = t`, in that order: the
        // accumulated length is updated before the cursor moves.
        const double next_arclen_last = *c->arclen_last + arc * dir;
        *c->arclen_last = next_arclen_last;
        *c->t_last = t;
        return next_arclen_last - c->target;
    };
    return solve_itp(f, &ctx, 0.0, 1.0, epsilon, 1, 0.2, -arclen_target,
                     total_arclen - arclen_target);
}

double solve_itp(double (*f)(double, void*), void* ctx, double a, double b, double epsilon,
                 size_t n0, double k1, double ya, double yb) {
    double lo = a;
    double hi = b;
    double ylo = ya;
    double yhi = yb;

    // `(((b - a) / epsilon).log2().ceil() - 1.0).max(0.0) as usize`, then
    // `epsilon * (1u64 << nmax)`. The cast to `usize` truncates toward zero,
    // which for a non-negative value is `floor`; writing `size_t(x)` reproduces
    // it, while `std::ceil` alone would round twice.
    const double n1_2 = std::max(std::ceil(std::log2((hi - lo) / epsilon)) - 1.0, 0.0);
    const size_t nmax = n0 + size_t(n1_2);
    double scaled_epsilon = epsilon * double(uint64_t(1) << (nmax & 63));

    while (hi - lo > 2.0 * epsilon) {
        const double x1_2 = 0.5 * (lo + hi);
        const double r = scaled_epsilon - 0.5 * (hi - lo);
        const double xf = (yhi * lo - ylo * hi) / (yhi - ylo);
        const double sigma = x1_2 - xf;
        // k2 is hardwired to 2 in kurbo.
        const double delta = k1 * (hi - lo) * (hi - lo);
        const double xt = delta <= std::abs(x1_2 - xf)
                              ? xf + std::copysign(delta, sigma)
                              : x1_2;
        const double xitp = std::abs(xt - x1_2) <= r ? xt : x1_2 - std::copysign(r, sigma);
        const double yitp = f(xitp, ctx);
        if (yitp > 0.0) {
            hi = xitp;
            yhi = yitp;
        } else if (yitp < 0.0) {
            lo = xitp;
            ylo = yitp;
        } else {
            return xitp;
        }
        scaled_epsilon *= 0.5;
    }
    // `solve_itp` returns the midpoint of the final bracket.
    return 0.5 * (lo + hi);
}

} // namespace kurbo
