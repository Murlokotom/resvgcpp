// Shared vector types of filtra_kernels, split out of `simd.hpp` so the
// optional AVX2 backend (`simd_avx2.hpp`) and the scalar operations can both
// see them without an include cycle:
//
//   simd_types.hpp   <- simd.hpp, simd_avx2.hpp
//   simd_avx2.hpp    <- simd.hpp
//
// Only the type aliases and the scalar `Vec` live here.

#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace filtra_kernels {

namespace detail {

/// The unsigned type of `T`, or `T` itself for floats.
template<typename T, bool = std::is_integral_v<T>>
struct unsigned_of {
    using type = T;
};

template<typename T>
struct unsigned_of<T, true> {
    using type = std::make_unsigned_t<T>;
};

} // namespace detail

/// A vector of `N` lanes of `T`, one per element (scalar emulation of a SIMD vector).
template<typename T, size_t N>
struct Vec {
    std::array<T, N> v{};

    /// `x` reduced to the range of `T`, wrapping modulo 2^bits like a SIMD lane.
    static T wrapping(T x) {
        if constexpr (std::is_integral_v<T>) {
            if constexpr (std::is_signed_v<T>) {
                return static_cast<T>(static_cast<std::make_unsigned_t<T>>(x));
            } else {
                return static_cast<T>(x);
            }
        } else {
            return x;
        }
    }

    static constexpr Vec splat(T x) {
        Vec r;
        r.v.fill(x);
        return r;
    }

    static Vec from_slice(const T* p) {
        Vec r;
        std::memcpy(r.v.data(), p, N * sizeof(T));
        return r;
    }

    static Vec from_array(const std::array<T, N>& a) { return Vec{a}; }

    void store_slice(T* p) const { std::memcpy(p, v.data(), N * sizeof(T)); }

    T& operator[](size_t i) { return v[i]; }
    const T& operator[](size_t i) const { return v[i]; }

    using unsigned_type = typename detail::unsigned_of<T>::type;
    using U = unsigned_type;
    using value_type = T;

    Vec operator+(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = wrapping(v[i] + rhs.v[i]);
        return r;
    }
    Vec operator-(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = wrapping(v[i] - rhs.v[i]);
        return r;
    }
    Vec operator-() const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = wrapping(static_cast<T>(-v[i]));
        return r;
    }
    Vec operator*(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) {
            if constexpr (std::is_integral_v<T>) {
                r.v[i] = static_cast<T>(static_cast<U>(static_cast<U>(v[i]) * static_cast<U>(rhs.v[i])));
            } else {
                r.v[i] = v[i] * rhs.v[i];
            }
        }
        return r;
    }
    Vec operator/(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = static_cast<T>(v[i] / rhs.v[i]);
        return r;
    }
    Vec operator&(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = static_cast<T>(static_cast<U>(v[i]) & static_cast<U>(rhs.v[i]));
        return r;
    }
    Vec operator|(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = static_cast<T>(static_cast<U>(v[i]) | static_cast<U>(rhs.v[i]));
        return r;
    }
    Vec operator^(const Vec& rhs) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = static_cast<T>(static_cast<U>(v[i]) ^ static_cast<U>(rhs.v[i]));
        return r;
    }
    Vec operator~() const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) r.v[i] = static_cast<T>(static_cast<U>(~static_cast<U>(v[i])));
        return r;
    }
    Vec operator<<(int shift) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) {
            r.v[i] = static_cast<T>(static_cast<U>(static_cast<U>(v[i]) << shift));
        }
        return r;
    }
    Vec operator>>(int shift) const {
        Vec r;
        for (size_t i = 0; i < N; i += 1) {
            if constexpr (std::is_signed_v<T>) {
                r.v[i] = static_cast<T>(v[i] >> shift);
            } else {
                r.v[i] = static_cast<T>(static_cast<U>(v[i]) >> shift);
            }
        }
        return r;
    }
    Vec& operator+=(const Vec& rhs) { return *this = *this + rhs; }
    Vec& operator-=(const Vec& rhs) { return *this = *this - rhs; }
    Vec& operator*=(const Vec& rhs) { return *this = *this * rhs; }

    bool operator==(const Vec&) const = default;
};

using u8x32 = Vec<uint8_t, 32>;
using u8x16 = Vec<uint8_t, 16>;
using u16x16 = Vec<uint16_t, 16>;
using i16x16 = Vec<int16_t, 16>;
using u32x8 = Vec<uint32_t, 8>;
using i32x8 = Vec<int32_t, 8>;
using f32x4 = Vec<float, 4>;
using f32x8 = Vec<float, 8>;

/// The mask of a lane-wise comparison: all ones or all zeros.
template<typename T, size_t N>
using Mask = Vec<std::conditional_t<sizeof(T) == 1, uint8_t,
                    std::conditional_t<sizeof(T) == 2, uint16_t, uint32_t>>, N>;

template<typename To, typename From>
To bitcast(const From& value) {
    static_assert(sizeof(To) == sizeof(From));
    return std::bit_cast<To>(value);
}

} // namespace filtra_kernels
