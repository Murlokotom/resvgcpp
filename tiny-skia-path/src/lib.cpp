// Port of tiny-skia-path/src/lib.rs

#include "lib.hpp"
#include "f32x2_t.hpp"

namespace tiny_skia_path {

Point Point::from_f32x2(const f32x2& r) {
    return Point::from_xy(r.x(), r.y());
}

f32x2 Point::to_f32x2() const {
    return f32x2::new_(x, y);
}

bool Point::set_length_from(float x_, float y_, float length, std::optional<float>* orig_length) {
    float x = x_;
    float y = y_;
    // our mag2 step overflowed to infinity, so use doubles instead.
    // much slower, but needed when x or y are very large, other wise we
    // divide by inf. and return (0,0) vector.
    double xx = static_cast<double>(x);
    double yy = static_cast<double>(y);
    double dmag = std::sqrt(xx * xx + yy * yy);
    double dscale = static_cast<double>(length) / dmag;
    x *= static_cast<float>(dscale);
    y *= static_cast<float>(dscale);

    // check if we're not finite, or we're zero-length
    if (!std::isfinite(x) || !std::isfinite(y) || (x == 0.0f && y == 0.0f)) {
        *this = Point::zero();
        return false;
    }

    float mag = 0.0f;
    if (orig_length != nullptr) {
        mag = static_cast<float>(dmag);
    }

    *this = Point::from_xy(x, y);

    if (orig_length != nullptr) {
        *orig_length = mag;
    }

    return true;
}

} // namespace tiny_skia_path
