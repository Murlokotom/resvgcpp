// Port of tiny-skia-path/src/floating_point.rs
// Copyright 2006 The Android Open Source Project
// Copyright 2020 Yevhenii Reizner
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <cstdint>
#include <cmath>
#include <bit>
#include <optional>
#include <limits>
#include <algorithm>
#include <cassert>

#include "scalar.hpp"

namespace tiny_skia_path {

// Minimal strict_num equivalents for tiny-skia-path port.

class FiniteF32 {
public:
    FiniteF32() = default;

    static std::optional<FiniteF32> new_(float n) {
        if (std::isfinite(n)) {
            return FiniteF32(n);
        }
        return std::nullopt;
    }

    static FiniteF32 new_unchecked(float n) {
        return FiniteF32(n);
    }

    float get() const { return n; }

    bool operator==(const FiniteF32&) const = default;
    auto operator<(const FiniteF32& other) const { return n < other.n; }
    auto operator<=(const FiniteF32& other) const { return n <= other.n; }
    auto operator>(const FiniteF32& other) const { return n > other.n; }
    auto operator>=(const FiniteF32& other) const { return n >= other.n; }

private:
    explicit FiniteF32(float n_) : n(n_) {}
    float n = 0.0f;
};

class NonZeroPositiveF32 {
public:
    static std::optional<NonZeroPositiveF32> new_(float n) {
        if (std::isfinite(n) && n > 0.0f) {
            return NonZeroPositiveF32(n);
        }
        return std::nullopt;
    }

    static NonZeroPositiveF32 new_unchecked(float n) {
        return NonZeroPositiveF32(n);
    }

    float get() const { return n; }

    bool operator==(const NonZeroPositiveF32&) const = default;

private:
    explicit NonZeroPositiveF32(float n_) : n(n_) {}
    float n = 0.0f;
};

class NormalizedF32 {
public:
    static std::optional<NormalizedF32> new_(float n) {
        if (std::isfinite(n) && n >= 0.0f && n <= 1.0f) {
            return NormalizedF32(n);
        }
        return std::nullopt;
    }

    static NormalizedF32 new_unchecked(float n) {
        return NormalizedF32(n);
    }

    static NormalizedF32 new_clamped(float n) {
        if (n <= 0.0f) return NormalizedF32(0.0f);
        if (n >= 1.0f) return NormalizedF32(1.0f);
        return NormalizedF32(n);
    }

    // Port of strict-num `NormalizedF32::new_u8`: `f32::from(n) / 255.0`.
    // Division, not multiplication by the reciprocal - the two differ in the
    // last bit for 126 of the 256 byte values.
    static NormalizedF32 new_u8(uint8_t n) {
        return NormalizedF32(static_cast<float>(n) / 255.0f);
    }

    static const NormalizedF32 ZERO;
    static const NormalizedF32 ONE;

    float get() const { return n; }

    bool operator==(const NormalizedF32&) const = default;

private:
    explicit NormalizedF32(float n_) : n(n_) {}
    float n = 0.0f;
};

inline const NormalizedF32 NormalizedF32::ZERO = NormalizedF32::new_unchecked(0.0f);
inline const NormalizedF32 NormalizedF32::ONE = NormalizedF32::new_unchecked(1.0f);

inline constexpr float FLOAT_PI = 3.14159265f;

// const MAX_I32_FITS_IN_F32: f32 = 2147483520.0;
inline constexpr float MAX_I32_FITS_IN_F32 = 2147483520.0f;
// const MIN_I32_FITS_IN_F32: f32 = -MAX_I32_FITS_IN_F32;
inline constexpr float MIN_I32_FITS_IN_F32 = -MAX_I32_FITS_IN_F32;

template<typename T>
struct SaturateCast;

template<>
struct SaturateCast<float> {
    static int32_t saturate_from(float x) {
        x = (x < MAX_I32_FITS_IN_F32) ? x : MAX_I32_FITS_IN_F32;
        x = (x > MIN_I32_FITS_IN_F32) ? x : MIN_I32_FITS_IN_F32;
        return static_cast<int32_t>(x);
    }
};

template<>
struct SaturateCast<double> {
    static int32_t saturate_from(double x) {
        x = (x < static_cast<double>((std::numeric_limits<int32_t>::max)())) ? x : static_cast<double>((std::numeric_limits<int32_t>::max)());
        x = (x > static_cast<double>((std::numeric_limits<int32_t>::min)())) ? x : static_cast<double>((std::numeric_limits<int32_t>::min)());
        return static_cast<int32_t>(x);
    }
};

struct SaturateRound {
    static int32_t saturate_floor(float x) {
        return SaturateCast<float>::saturate_from(std::floor(x));
    }

    static int32_t saturate_ceil(float x) {
        return SaturateCast<float>::saturate_from(std::ceil(x));
    }

    static int32_t saturate_round(float x) {
        return SaturateCast<float>::saturate_from(std::floor(x) + 0.5f);
    }
};

// sign_bit_to_2s_compliment and f32_as_2s_compliment are defined in scalar.hpp
// to avoid circular dependency issues; scalar.hpp is included above.

class NormalizedF32Exclusive {
public:
    NormalizedF32Exclusive() : inner(FiniteF32::new_unchecked(0.0f)) {}

    static NormalizedF32Exclusive HALF() { return NormalizedF32Exclusive(FiniteF32::new_unchecked(0.5f)); }
    static NormalizedF32Exclusive ANY() { return HALF(); }

    static std::optional<NormalizedF32Exclusive> new_(float n) {
        if (n > 0.0f && n < 1.0f) {
            auto f = FiniteF32::new_(n);
            if (f) return NormalizedF32Exclusive(*f);
        }
        return std::nullopt;
    }

    static NormalizedF32Exclusive new_bounded(float n) {
        n = scalar::bound(n, std::numeric_limits<float>::epsilon(), 1.0f - std::numeric_limits<float>::epsilon());
        assert(std::isfinite(n));
        return NormalizedF32Exclusive(FiniteF32::new_unchecked(n));
    }

    float get() const { return inner.get(); }

    NormalizedF32 to_normalized() const {
        return NormalizedF32::new_unchecked(inner.get());
    }

    bool operator==(const NormalizedF32Exclusive&) const = default;
    auto operator<(const NormalizedF32Exclusive& other) const { return inner < other.inner; }

private:
    explicit NormalizedF32Exclusive(FiniteF32 f) : inner(f) {}
    FiniteF32 inner;
};

} // namespace tiny_skia_path
