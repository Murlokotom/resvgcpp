// Port of tiny-skia-path/src/scalar.rs
// Copyright 2006 The Android Open Source Project
// Copyright 2020 Yevhenii Reizner
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <cstdint>
#include <cmath>
#include <algorithm>
#include <cassert>
#include <limits>

namespace tiny_skia_path {

inline int32_t sign_bit_to_2s_compliment(int32_t x) {
    if (x < 0) {
        x &= 0x7FFFFFFF;
        x = -x;
    }
    return x;
}

inline int32_t f32_as_2s_compliment(float x) {
    return sign_bit_to_2s_compliment(std::bit_cast<int32_t>(x));
}

inline constexpr float SCALAR_MAX = 3.402823466e+38f;
inline constexpr float SCALAR_NEARLY_ZERO = 1.0f / static_cast<float>(1 << 12);
inline constexpr float SCALAR_ROOT_2_OVER_2 = 0.707106781f;

namespace scalar {

    inline float half(float self) { return self * 0.5f; }

    inline float ave(float self, float other) { return (self + other) * 0.5f; }

    inline float sqr(float self) { return self * self; }

    inline float invert(float self) { return 1.0f / self; }

    // Works just like SkTPin, returning `max` for NaN/inf.
    inline float bound(float self, float min, float max) {
        return std::max(min, std::min(self, max));
    }

    inline bool is_nearly_equal(float self, float other) {
        return std::fabs(self - other) <= SCALAR_NEARLY_ZERO;
    }

    inline bool is_nearly_equal_within_tolerance(float self, float other, float tolerance) {
        return std::fabs(self - other) <= tolerance;
    }

    inline bool is_nearly_zero_within_tolerance(float self, float tolerance) {
        assert(tolerance >= 0.0f);
        return std::fabs(self) <= tolerance;
    }

    inline bool is_nearly_zero(float self) {
        return is_nearly_zero_within_tolerance(self, SCALAR_NEARLY_ZERO);
    }

    inline bool almost_dequal_ulps(float self, float other) {
        // const ULPS_EPSILON: i32 = 16;
        constexpr int32_t ULPS_EPSILON = 16;
        int32_t a_bits = f32_as_2s_compliment(self);
        int32_t b_bits = f32_as_2s_compliment(other);
        // a_bits < b_bits + ULPS_EPSILON && b_bits < a_bits + ULPS_EPSILON
        return a_bits < b_bits + ULPS_EPSILON && b_bits < a_bits + ULPS_EPSILON;
    }

} // namespace scalar

} // namespace tiny_skia_path
