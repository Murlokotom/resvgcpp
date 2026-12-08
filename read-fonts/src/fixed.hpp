// Port of font-types-0.12.7/src/fixed.rs (the fixed-point scalars `usvg` text
// reaches through `read-fonts`).
//
// Every operation mirrors the Rust definition bit for bit, including the
// rounding constants: glyph placement, composite transforms and outline
// midpoints all depend on them, so `Fixed::operator*` rounds like Rust rather
// than truncating.
#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace font_types {

namespace detail {

/// Port of `wrapping_abs`: negate through the unsigned type so `INT_MIN` stays
/// defined and stays itself, as in Rust.
template <typename T>
constexpr T wrapping_abs(T v) {
    using U = std::make_unsigned_t<T>;
    return v < 0 ? T(U(0) - U(v)) : v;
}

/// Rust's `as` from float to integer saturates at the bounds and truncates
/// toward zero; C++ would be undefined outside the range. Every caller here is
/// a font metric, so saturating is the faithful choice.
template <typename T>
constexpr T float_to_int(double v) {
    if (!(v == v)) return T(0);
    if (v <= double(std::numeric_limits<T>::min())) return std::numeric_limits<T>::min();
    if (v >= double(std::numeric_limits<T>::max())) return std::numeric_limits<T>::max();
    return T(v);
}

} // namespace detail

/// Port of the `fixed_impl!` macro. `Self` is the concrete wrapper so the
/// arithmetic operators keep their type, matching Rust's `impl Add for $name`.
template <typename Self, typename T, int FRACT_BITS>
struct FixedBase {
    T bits = 0;

    static constexpr T ONE = T(T(1) << FRACT_BITS);
    static constexpr T INT_MASK = T(T(~T(0)) << FRACT_BITS);
    static constexpr T ROUND = T(T(1) << (FRACT_BITS - 1));

    constexpr FixedBase() = default;
    constexpr explicit FixedBase(T b) : bits(b) {}

    static constexpr Self from_bits(T b) { return Self(b); }
    constexpr T to_bits() const { return bits; }

    /// Port of `round`: `(bits.wrapping_add(ROUND)) & INT_MASK`.
    constexpr Self round() const {
        using U = std::make_unsigned_t<T>;
        return Self(T(U(bits) + U(ROUND)) & INT_MASK);
    }

    /// Port of `abs` (`wrapping_abs`).
    constexpr Self abs() const { return Self(detail::wrapping_abs(bits)); }

    /// Port of `floor`: `bits & INT_MASK`.
    constexpr Self floor() const { return Self(T(bits & INT_MASK)); }

    /// Port of `fract`: `bits.wrapping_sub(floor().bits)`.
    constexpr Self fract() const {
        using U = std::make_unsigned_t<T>;
        return Self(T(U(bits) - U(this->floor().bits)));
    }

    constexpr Self operator+(const Self& o) const {
        using U = std::make_unsigned_t<T>;
        return Self(T(U(bits) + U(o.bits)));
    }
    constexpr Self operator-(const Self& o) const {
        using U = std::make_unsigned_t<T>;
        return Self(T(U(bits) - U(o.bits)));
    }
    constexpr Self operator-() const {
        using U = std::make_unsigned_t<T>;
        return Self(T(U(0) - U(bits)));
    }
    constexpr Self& operator+=(const Self& o) { return *this = *this + o; }
    constexpr Self& operator-=(const Self& o) { return *this = *this - o; }

    constexpr bool operator==(const Self& o) const { return bits == o.bits; }
    constexpr bool operator!=(const Self& o) const { return bits != o.bits; }
    constexpr bool operator<(const Self& o) const { return bits < o.bits; }
    constexpr bool operator>(const Self& o) const { return bits > o.bits; }
    constexpr bool operator<=(const Self& o) const { return bits <= o.bits; }
    constexpr bool operator>=(const Self& o) const { return bits >= o.bits; }

    /// Port of the `float_conv!` `from_f64`:
    /// `(x * ONE as f64 + frac) as _` with `frac` = `+0.5` for a positive sign
    /// bit and `-0.5` otherwise.
    static Self from_f64(double x) {
        const double frac = (std::signbit(x) ? 0.0 : 1.0) - 0.5;
        return Self(detail::float_to_int<T>(x * double(ONE) + frac));
    }

    /// Port of the `float_conv!` `to_f64`: `int + fract / ONE`, in `f64`.
    constexpr double to_f64() const {
        const double i = double(T(bits & INT_MASK) >> FRACT_BITS);
        const double f = double(T(bits & T(~INT_MASK)));
        return i + f / double(ONE);
    }

    /// Port of the `float_conv!` `to_f32`: the same split, in `f32`.
    constexpr float to_f32() const {
        const float i = float(T(bits & INT_MASK) >> FRACT_BITS);
        const float f = float(T(bits & T(~INT_MASK)));
        return i + f / float(ONE);
    }
};

struct F26Dot6;

/// Port of `Fixed` (32.16).
struct Fixed : FixedBase<Fixed, int32_t, 16> {
    using Base = FixedBase<Fixed, int32_t, 16>;
    using Base::Base;
    using Base::operator+;
    using Base::operator-;

    static constexpr Fixed from_i32(int32_t v) {
        using U = std::make_unsigned_t<int32_t>;
        return Fixed(int32_t(U(v) << 16));
    }

    /// Port of `Fixed::Mul`: `((ab + 0x8000 - (ab < 0)) >> 16) as i32`.
    constexpr Fixed operator*(const Fixed& o) const {
        const int64_t ab = int64_t(bits) * int64_t(o.bits);
        return Fixed(int32_t((ab + 0x8000 - (ab < 0 ? 1 : 0)) >> 16));
    }

    /// Port of `Fixed::Div`.
    Fixed operator/(const Fixed& o) const {
        const bool sign = (bits < 0) != (o.bits < 0);
        const uint64_t au = bits < 0 ? uint64_t(-int64_t(bits)) : uint64_t(bits);
        const uint64_t bu = o.bits < 0 ? uint64_t(-int64_t(o.bits)) : uint64_t(o.bits);
        const uint32_t q = bu == 0 ? 0x7FFFFFFFu : uint32_t(((au << 16) + (bu >> 1)) / bu);
        return Fixed(sign ? int32_t(uint32_t(0) - q) : int32_t(q));
    }

    /// Port of `Fixed::mul_div`.
    Fixed mul_div(const Fixed& a, const Fixed& b) const {
        int sign = 1;
        uint64_t su = uint64_t(int64_t(bits));
        uint64_t au = uint64_t(int64_t(a.bits));
        uint64_t bu = uint64_t(int64_t(b.bits));
        if (bits < 0) {
            su = uint64_t(0) - su;
            sign = -1;
        }
        if (a.bits < 0) {
            au = uint64_t(0) - au;
            sign = -sign;
        }
        if (b.bits < 0) {
            bu = uint64_t(0) - bu;
            sign = -sign;
        }
        const uint64_t result = bu > 0 ? (su * au + (bu >> 1)) / bu : 0x7FFFFFFF;
        return Fixed(sign < 0 ? int32_t(uint32_t(0) - uint32_t(result)) : int32_t(result));
    }

    /// Port of `Fixed::to_i32`: `(bits + 0x8000) >> 16`.
    constexpr int32_t to_i32() const {
        using U = std::make_unsigned_t<int32_t>;
        return int32_t(U(bits) + U(0x8000)) >> 16;
    }

    /// Port of `Fixed::to_f26dot6`: `(bits + 0x200) >> 10`.
    constexpr F26Dot6 to_f26dot6() const;
    /// Port of `Fixed::to_f2dot14`: `(bits + 2) >> 2`, truncated to `i16`.
    constexpr struct F2Dot14 to_f2dot14() const;
};

/// Port of `F26Dot6` (32.6).
struct F26Dot6 : FixedBase<F26Dot6, int32_t, 6> {
    using Base = FixedBase<F26Dot6, int32_t, 6>;
    using Base::Base;
    using Base::operator+;
    using Base::operator-;

    /// Port of `F26Dot6::from_i32`: `i << 6`.
    static constexpr F26Dot6 from_i32(int32_t v) {
        using U = std::make_unsigned_t<int32_t>;
        return F26Dot6(int32_t(U(v) << 6));
    }

    /// Port of `F26Dot6::Mul`.
    constexpr F26Dot6 operator*(const F26Dot6& o) const {
        const int64_t ab = int64_t(bits) * int64_t(o.bits);
        return F26Dot6(int32_t((ab + 32 - (ab < 0 ? 1 : 0)) >> 6));
    }

    /// Port of `F26Dot6::to_i32`: `(bits + 32) >> 6`.
    constexpr int32_t to_i32() const {
        using U = std::make_unsigned_t<int32_t>;
        return int32_t(U(bits) + U(32)) >> 6;
    }

    /// Port of `F26Dot6::to_f32`: `bits as f32 * (1.0 / 64.0)`.
    constexpr float to_f32() const { return float(bits) * (1.0f / 64.0f); }
};

/// Port of `F2Dot14` (16.14).
struct F2Dot14 : FixedBase<F2Dot14, int16_t, 14> {
    using Base = FixedBase<F2Dot14, int16_t, 14>;
    using Base::Base;
    using Base::operator+;
    using Base::operator-;

    /// Port of `F2Dot14::to_f32`: `bits as f32 * (1.0 / 16384.0)`.
    constexpr float to_f32() const { return float(bits) * (1.0f / 16384.0f); }

    /// Port of `F2Dot14::to_fixed`: `Fixed(bits as i32 << 2)`.
    constexpr Fixed to_fixed() const { return Fixed(int32_t(bits) << 2); }
};

/// Port of `F48Dot16` (64.16), which the `read-fonts` metrics types use.
struct F48Dot16 {
    int64_t bits = 0;

    constexpr F48Dot16() = default;
    constexpr explicit F48Dot16(int64_t b) : bits(b) {}

    static constexpr F48Dot16 from_bits(int64_t b) { return F48Dot16(b); }
    static constexpr F48Dot16 from_i32(int32_t v) { return F48Dot16(int64_t(v) << 16); }

    /// Port of the `float_conv!` `from_f64`: `(x * ONE as f64 + frac) as _`
    /// with `frac` = `+0.5` for a positive sign bit and `-0.5` otherwise.
    static F48Dot16 from_f64(double x) {
        const double frac = (std::signbit(x) ? 0.0 : 1.0) - 0.5;
        return F48Dot16(detail::float_to_int<int64_t>(x * 65536.0 + frac));
    }

    constexpr F48Dot16 operator+(const F48Dot16& o) const { return F48Dot16(bits + o.bits); }
    constexpr F48Dot16 operator-(const F48Dot16& o) const { return F48Dot16(bits - o.bits); }
    constexpr F48Dot16 operator-() const { return F48Dot16(int64_t(uint64_t(0) - uint64_t(bits))); }

    /// Port of `F48Dot16::abs`.
    constexpr F48Dot16 abs() const { return F48Dot16(detail::wrapping_abs(bits)); }

    /// Port of `F48Dot16::to_i64`: `(bits + 0x8000) >> 16`.
    constexpr int64_t to_i64() const {
        using U = std::make_unsigned_t<int64_t>;
        return int64_t(U(bits) + U(0x8000)) >> 16;
    }
    constexpr int32_t to_i32() const { return int32_t(to_i64()); }
    /// Port of `F48Dot16::to_f32`: `bits as f64 * (1.0 / 65536.0)` then `as f32`.
    float to_f32() const { return float(double(bits) * (1.0 / 65536.0)); }
    constexpr double to_f64() const { return double(bits) * (1.0 / 65536.0); }

    constexpr bool operator==(const F48Dot16& o) const { return bits == o.bits; }
    constexpr bool operator!=(const F48Dot16& o) const { return bits != o.bits; }
    constexpr bool operator<(const F48Dot16& o) const { return bits < o.bits; }
};

inline constexpr F26Dot6 Fixed::to_f26dot6() const {
    using U = std::make_unsigned_t<int32_t>;
    return F26Dot6(int32_t(U(bits) + U(0x200)) >> 10);
}

inline constexpr F2Dot14 Fixed::to_f2dot14() const {
    using U = std::make_unsigned_t<int32_t>;
    return F2Dot14(int16_t(int32_t(U(bits) + U(2)) >> 2));
}

} // namespace font_types
