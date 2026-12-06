// Port of tiny-skia/src/math.rs

#pragma once

#include <cstdint>
#include <algorithm>
#include <bit>
#include <cmath>
#include <type_traits>

#include "lib.hpp"

namespace tiny_skia {

inline const LengthU32 LENGTH_U32_ONE = *LengthU32::new_(1);

inline int32_t left_shift(int32_t value, int32_t shift) {
    return static_cast<int32_t>(static_cast<uint32_t>(value) << shift);
}

inline int64_t left_shift64(int64_t value, int32_t shift) {
    return static_cast<int64_t>(static_cast<uint64_t>(value) << shift);
}

template <typename T>
inline T bound(T min, T value, T max) {
    return std::min(max, std::max(value, min));
}

inline float approx_powf(float x, float y) {
    if (x == 0.0f || x == 1.0f) {
        return x;
    }

    float e = static_cast<float>(std::bit_cast<uint32_t>(x)) * (1.0f / static_cast<float>(1 << 23));
    float m = std::bit_cast<float>((std::bit_cast<uint32_t>(x) & 0x007fffffu) | 0x3f000000u);

    float log2_x = e - 124.225514990f - 1.498030302f * m - 1.725879990f / (0.3520887068f + m);

    float xx = log2_x * y;

    float f = xx - std::floor(xx);

    float a = xx + 121.274057500f;
    a -= f * 1.490129070f;
    a += 27.728023300f / (4.84252568f - f);
    a *= static_cast<float>(1 << 23);

    if (a < static_cast<float>(std::bit_cast<uint32_t>(INFINITY))) {
        if (a > 0.0f) {
            return std::bit_cast<float>(static_cast<uint32_t>(std::round(a)));
        } else {
            return 0.0f;
        }
    } else {
        return INFINITY;
    }
}

} // namespace tiny_skia
