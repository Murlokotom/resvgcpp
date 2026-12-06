// Port of filtra_kernels/src/simd.rs
// C++ deviation: filtra_kernels is written against `fearless_simd`, which
// selects AVX2/SSE2/NEON at runtime and exposes vectors such as `u8x32`,
// `u16x16`, `u32x8` and `f32x8`. This port keeps the same per-lane semantics
// with a scalar `Vec<T, N>` that holds one lane per element, so every kernel
// performs the same arithmetic without a SIMD backend. `dispatch!` collapses
// into a plain call (see dispatch.hpp).

#pragma once

#include "pixmap.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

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

    // Integer arithmetic wraps modulo 2^bits, as SIMD lanes do. Doing it through the unsigned type
    // keeps the intermediate results from overflowing a promoted `int`.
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

/// Lane-wise minimum, as `_mm_min_ps`: `a < b ? a : b`.
template<typename T, size_t N>
Vec<T, N> min(const Vec<T, N>& a, const Vec<T, N>& b) {
    Vec<T, N> r;
    for (size_t i = 0; i < N; i += 1) r.v[i] = a.v[i] < b.v[i] ? a.v[i] : b.v[i];
    return r;
}

/// Lane-wise maximum, as `_mm_max_ps`: `a > b ? a : b`.
template<typename T, size_t N>
Vec<T, N> max(const Vec<T, N>& a, const Vec<T, N>& b) {
    Vec<T, N> r;
    for (size_t i = 0; i < N; i += 1) r.v[i] = a.v[i] > b.v[i] ? a.v[i] : b.v[i];
    return r;
}

template<typename T, size_t N>
Mask<T, N> le(const Vec<T, N>& a, const Vec<T, N>& b) {
    Mask<T, N> r;
    using M = typename Mask<T, N>::value_type;
    for (size_t i = 0; i < N; i += 1) r.v[i] = a.v[i] <= b.v[i] ? static_cast<M>(~M(0)) : M(0);
    return r;
}

template<typename T, size_t N>
Mask<T, N> ge(const Vec<T, N>& a, const Vec<T, N>& b) {
    return le(b, a);
}

template<typename T, size_t N>
Mask<T, N> lt(const Vec<T, N>& a, const Vec<T, N>& b) {
    Mask<T, N> r;
    using M = typename Mask<T, N>::value_type;
    for (size_t i = 0; i < N; i += 1) r.v[i] = a.v[i] < b.v[i] ? static_cast<M>(~M(0)) : M(0);
    return r;
}

template<typename T, size_t N>
Mask<T, N> gt(const Vec<T, N>& a, const Vec<T, N>& b) {
    return lt(b, a);
}

/// Picks `t` where the mask lane is set, `f` otherwise.
template<typename T, size_t N, typename M>
Vec<T, N> select(const Vec<M, N>& mask, const Vec<T, N>& t, const Vec<T, N>& f) {
    Vec<T, N> r;
    for (size_t i = 0; i < N; i += 1) r.v[i] = mask.v[i] != 0 ? t.v[i] : f.v[i];
    return r;
}

inline f32x8 abs(const f32x8& a) {
    f32x8 r;
    for (size_t i = 0; i < 8; i += 1) r.v[i] = std::fabs(a.v[i]);
    return r;
}

inline f32x4 abs(const f32x4& a) {
    f32x4 r;
    for (size_t i = 0; i < 4; i += 1) r.v[i] = std::fabs(a.v[i]);
    return r;
}

inline f32x8 sqrt(const f32x8& a) {
    f32x8 r;
    for (size_t i = 0; i < 8; i += 1) r.v[i] = std::sqrt(a.v[i]);
    return r;
}

inline f32x8 floor(const f32x8& a) {
    f32x8 r;
    for (size_t i = 0; i < 8; i += 1) r.v[i] = std::floor(a.v[i]);
    return r;
}

inline f32x8 ceil(const f32x8& a) {
    f32x8 r;
    for (size_t i = 0; i < 8; i += 1) r.v[i] = std::ceil(a.v[i]);
    return r;
}

inline f32x8 trunc(const f32x8& a) {
    f32x8 r;
    for (size_t i = 0; i < 8; i += 1) r.v[i] = std::trunc(a.v[i]);
    return r;
}

inline f32x4 trunc(const f32x4& a) {
    f32x4 r;
    for (size_t i = 0; i < 4; i += 1) r.v[i] = std::trunc(a.v[i]);
    return r;
}

/// `round`, as the AVX2 kernel: `trunc(a + copysign(next_down(0.5), a))`.
inline f32x8 round(const f32x8& a) {
    f32x8 r;
    const float bias = 0.49999997f;
    for (size_t i = 0; i < 8; i += 1) {
        r.v[i] = std::trunc(a.v[i] + std::copysign(bias, a.v[i]));
    }
    return r;
}

/// Fused multiply-add, as the AVX2 kernels compute it.
inline f32x8 mul_add(const f32x8& a, const f32x8& b, const f32x8& c) {
    f32x8 r;
    for (size_t i = 0; i < 8; i += 1) r.v[i] = std::fma(a.v[i], b.v[i], c.v[i]);
    return r;
}

inline f32x4 mul_add(const f32x4& a, const f32x4& b, const f32x4& c) {
    f32x4 r;
    for (size_t i = 0; i < 4; i += 1) r.v[i] = std::fma(a.v[i], b.v[i], c.v[i]);
    return r;
}

/// `_mm256_cvttps_epi32`, which the dispatched AVX2 kernels use: truncation towards zero, and
/// `INT32_MIN` ("integer indefinite") for NaN and out-of-range values.
template<typename To, typename From, size_t N>
To to_int(const Vec<From, N>& a) {
    using T = typename To::value_type;
    static_assert(std::is_same_v<T, int32_t>, "only i32x8 conversions are used");
    To r;
    for (size_t i = 0; i < N; i += 1) {
        const double value = static_cast<double>(a.v[i]);
        if (value > -2147483649.0 && value < 2147483648.0) {
            r.v[i] = static_cast<int32_t>(std::trunc(value));
        } else {
            r.v[i] = std::numeric_limits<int32_t>::min();
        }
    }
    return r;
}

/// The lower and upper halves of a vector.
template<typename T, size_t N>
std::pair<Vec<T, N / 2>, Vec<T, N / 2>> split(const Vec<T, N>& a) {
    std::pair<Vec<T, N / 2>, Vec<T, N / 2>> r;
    for (size_t i = 0; i < N / 2; i += 1) {
        r.first.v[i] = a.v[i];
        r.second.v[i] = a.v[i + N / 2];
    }
    return r;
}

template<typename T, size_t N>
Vec<T, N * 2> combine(const Vec<T, N>& a, const Vec<T, N>& b) {
    Vec<T, N * 2> r;
    for (size_t i = 0; i < N; i += 1) {
        r.v[i] = a.v[i];
        r.v[i + N] = b.v[i];
    }
    return r;
}

/// Interleaves two vectors of 8 32-bit lanes.
inline std::pair<u32x8, u32x8> interleave_u32x8(const u32x8& a, const u32x8& b) {
    u32x8 low;
    u32x8 high;
    for (size_t i = 0; i < 4; i += 1) {
        low.v[2 * i] = a.v[i];
        low.v[2 * i + 1] = b.v[i];
        high.v[2 * i] = a.v[i + 4];
        high.v[2 * i + 1] = b.v[i + 4];
    }
    return {low, high};
}

/// Splits the even- and odd-indexed lanes of two vectors.
inline std::pair<u32x8, u32x8> deinterleave_u32x8(const u32x8& a, const u32x8& b) {
    u32x8 even;
    u32x8 odd;
    for (size_t i = 0; i < 4; i += 1) {
        even.v[i] = a.v[2 * i];
        even.v[i + 4] = b.v[2 * i];
        odd.v[i] = a.v[2 * i + 1];
        odd.v[i + 4] = b.v[2 * i + 1];
    }
    return {even, odd};
}

inline f32x8 unzip_low(const f32x8& a, const f32x8& b) {
    f32x8 r;
    for (size_t i = 0; i < 4; i += 1) {
        r.v[i] = a.v[2 * i];
        r.v[i + 4] = b.v[2 * i];
    }
    return r;
}

/// The odd-indexed lanes of two vectors: `[a1, a3, a5, a7, b1, b3, b5, b7]`.
inline f32x8 unzip_high(const f32x8& a, const f32x8& b) {
    f32x8 r;
    for (size_t i = 0; i < 4; i += 1) {
        r.v[i] = a.v[2 * i + 1];
        r.v[i + 4] = b.v[2 * i + 1];
    }
    return r;
}

inline f32x8 combine_f32x4(const f32x4& a, const f32x4& b) { return combine(a, b); }

inline std::pair<f32x4, f32x4> split_f32x8(const f32x8& a) { return split(a); }

/// Premultiplied RGBA8 pixels with the alpha of the even and odd lanes.
struct Wide {
    u16x16 even;
    u16x16 odd;

    static Wide load(const uint8_t* bytes) { return from_pixels(u8x32::from_slice(bytes)); }

    static Wide from_pixels(const u8x32& pixels) {
        const u16x16 p = bitcast<u16x16>(pixels);
        const auto low = u16x16::splat(0x00ff);
        return Wide{p & low, p >> 8};
    }

    u8x32 pixels() const { return bitcast<u8x32>(even | (odd << 8)); }

    u16x16 alpha() const {
        const u32x8 o = bitcast<u32x8>(odd);
        const u32x8 moved = (o >> 16) | (o & u32x8::splat(0xffff0000u));
        return bitcast<u16x16>(moved);
    }
    void store(uint8_t* bytes) const { pixels().store_slice(bytes); }
};

/// Combines the color lanes of both pixels with the same function.
template<typename F>
Wide combine(const Wide& source, const Wide& backdrop, F f) {
    const u16x16 source_alpha = source.alpha();
    const u16x16 backdrop_alpha = backdrop.alpha();

    return Wide{
        f(source.even, source_alpha, backdrop.even, backdrop_alpha),
        f(source.odd, source_alpha, backdrop.odd, backdrop_alpha),
    };
}

/// Exact for `x` up to 255*255.
inline u16x16 div255(const u16x16& x) {
    const u16x16 biased = x + u16x16::splat(128);
    return (biased + (biased >> 8)) >> 8;
}

inline u16x16 source_over(const u16x16& cs, const u16x16& sa, const u16x16& cb,
                          const u16x16& /*ba*/) {
    return cs + div255(cb * (u16x16::splat(255) - sa));
}

/// The tail of `bytes` past its whole 32-byte chunks, zero-filled to 32 bytes.
inline std::array<uint8_t, 32> tail_chunk(std::span<const uint8_t> bytes) {
    std::array<uint8_t, 32> padded{};
    const size_t rest = bytes.size() % 32;
    if (rest != 0) {
        std::memcpy(padded.data(), bytes.data() + bytes.size() - rest, rest);
    }
    return padded;
}

/// Calls `f` with every 32-byte chunk of `output` and the matching input chunks.
template<size_t N, typename F>
void for_each_chunk(const std::array<std::span<const uint8_t>, N>& inputs,
                    std::span<uint8_t> output, F&& f) {
    const size_t full = output.size() / 32;
    const size_t tail = output.size() % 32;

    std::array<std::array<uint8_t, 32>, N> padded_inputs{};
    for (size_t k = 0; k < N; k += 1) {
        padded_inputs[k] = tail_chunk(inputs[k]);
    }
    std::array<uint8_t, 32> padded_output{};
    if (tail != 0) {
        std::memcpy(padded_output.data(), output.data() + full * 32, tail);
    }

    for (size_t i = 0; i < full + (tail != 0 ? 1 : 0); i += 1) {
        std::array<const uint8_t*, N> chunks{};
        for (size_t k = 0; k < N; k += 1) {
            chunks[k] = i < inputs[k].size() / 32 ? inputs[k].data() + i * 32
                                                 : padded_inputs[k].data();
        }

        f(i, chunks, i < full ? output.data() + i * 32 : padded_output.data());
    }

    if (tail != 0) {
        std::memcpy(output.data() + full * 32, padded_output.data(), tail);
    }
}

template<typename F>
void for_each_output_chunk(std::span<uint8_t> output, F&& f) {
    const std::array<std::span<const uint8_t>, 0> inputs{};
    for_each_chunk<0>(inputs, output, [&](size_t i, const std::array<const uint8_t*, 0>&,
                                          uint8_t* chunk) { f(i, chunk); });
}

/// Calls `f` with every 32-byte chunk of every segment that the inputs cover.
template<size_t N, typename F>
void for_each_pixel_chunk(const std::array<Source, N>& inputs, const Target& dst, F&& f) {
    std::array<IntRect, N> rects{};
    for (size_t k = 0; k < N; k += 1) rects[k] = inputs[k].rect();

    for_each_segment(dst, std::span<const IntRect>(rects), [&](int32_t y, int32_t x0, int32_t x1,
                                                               std::span<uint8_t> output) {
        std::array<std::span<const uint8_t>, N> rows{};
        for (size_t k = 0; k < N; k += 1) rows[k] = inputs[k].row_or_empty(y, x0, x1);

        for_each_chunk<N>(rows, output, [&](size_t, const std::array<const uint8_t*, N>& chunks,
                                            uint8_t* chunk) {
            std::array<const uint8_t*, N> copy = chunks;
            f(copy, chunk);
        });
    });
}

/// The four channels of 8 pixels as floats in `[0, 255]`.
inline std::array<f32x8, 4> unpack(const uint8_t* bytes) {
    const u32x8 pixels = bitcast<u32x8>(u8x32::from_slice(bytes));

    const auto channel = [&](int shift) {
        const u32x8 v = (pixels >> shift) & u32x8::splat(0xff);
        f32x8 r;
        for (size_t i = 0; i < 8; i += 1) r.v[i] = static_cast<float>(v.v[i]);
        return r;
    };

    return {channel(0), channel(8), channel(16), channel(24)};
}

inline void pack(const std::array<f32x8, 4>& channels, uint8_t* bytes) {
    const auto channel = [](const f32x8& value, int shift) {
        const f32x8 rounded = value + f32x8::splat(0.5f);
        const i32x8 ints = to_int<i32x8>(rounded);
        const u32x8 bits = bitcast<u32x8>(ints);
        return bits << shift;
    };

    const auto [r, g, b, a] = channels;

    (channel(r, 0) | channel(g, 8) | channel(b, 16) | channel(a, 24))
        .store_slice(reinterpret_cast<uint32_t*>(bytes));
}

inline std::array<f32x8, 4> unpremultiply(const std::array<f32x8, 4>& channels) {
    const auto [r, g, b, a] = channels;
    const f32x8 scale = f32x8::splat(1.0f) / max(a, f32x8::splat(1.0f));

    return {r * scale, g * scale, b * scale, a * f32x8::splat(1.0f / 255.0f)};
}

inline std::array<f32x8, 4> premultiply(const std::array<f32x8, 4>& channels) {
    const auto [r, g, b, a] = channels;
    const f32x8 alpha =
        max(min(a, f32x8::splat(1.0f)), f32x8::splat(0.0f)) * f32x8::splat(255.0f);
    const auto color = [&](const f32x8& value) {
        return max(min(value, f32x8::splat(1.0f)), f32x8::splat(0.0f)) * alpha;
    };

    return {color(r), color(g), color(b), alpha};
}

inline f32x8 pow(const f32x8& base, float exponent);

namespace detail {

constexpr float LN_2 = 0.6931471805599453f;

/// Writes `x = m * 2^k` with `m` in `[sqrt(0.5), sqrt(2))`, and takes `log2(m)` from the
/// series in `t = (m - 1) / (m + 1)`, which stays within `+-0.172`.
inline f32x8 log2(const f32x8& x) {
    const i32x8 bits = bitcast<i32x8>(x);
    const i32x8 k = (bits - i32x8::splat(0x3f3504f3)) >> 23;
    const f32x8 m = bitcast<f32x8>(bits - (k << 23));
    const f32x8 t = (m - f32x8::splat(1.0f)) / (m + f32x8::splat(1.0f));
    const f32x8 t2 = t * t;
    const auto c = [](float n) { return f32x8::splat(2.0f / (n * LN_2)); };

    f32x8 series = mul_add(t2, c(9.0f), c(7.0f));
    series = mul_add(t2, series, c(5.0f));
    series = mul_add(t2, series, c(3.0f));
    series = mul_add(t2, series, c(1.0f));

    f32x8 kf;
    for (size_t i = 0; i < 8; i += 1) kf.v[i] = static_cast<float>(k.v[i]);
    const f32x8 log = mul_add(t, series, kf);

    return select(gt(x, f32x8::splat(0.0f)), log, f32x8::splat(-std::numeric_limits<float>::infinity()));
}

/// Writes `x = n + f` with a whole `n` and `|f| <= 0.5`, and takes `2^f = e^(f ln 2)` from its
/// Taylor series.
inline f32x8 exp2(const f32x8& value) {
    const f32x8 x = max(min(value, f32x8::splat(126.0f)), f32x8::splat(-126.0f));
    const f32x8 n = round(x);
    const f32x8 f = (x - n) * f32x8::splat(LN_2);
    f32x8 series = f32x8::splat(1.0f);

    for (int k = 7; k >= 1; k -= 1) {
        series = mul_add(f * f32x8::splat(1.0f / static_cast<float>(k)), series, f32x8::splat(1.0f));
    }

    const i32x8 ni = to_int<i32x8>(n);
    const f32x8 scale = bitcast<f32x8>((ni + i32x8::splat(127)) << 23);

    return series * scale;
}

} // namespace detail

inline f32x8 pow(const f32x8& base, float exponent) {
    // `0^0` is 1, while `0 * log2(0)` would be NaN.
    if (exponent == 0.0f) {
        return f32x8::splat(1.0f);
    }

    return detail::exp2(detail::log2(base) * f32x8::splat(exponent));
}

} // namespace filtra_kernels