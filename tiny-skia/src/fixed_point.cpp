#include "fixed_point.hpp"

namespace tiny_skia::fdot6 {

FDot16 div(FDot6 a, FDot6 b) {
    assert(b != 0);

    if (static_cast<int32_t>(static_cast<int16_t>(a)) == a) {
        return left_shift(a, 16) / b;
    } else {
        return fdot16::div(a, b);
    }
}

} // namespace tiny_skia::fdot6
