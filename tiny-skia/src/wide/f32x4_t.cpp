#include "f32x4_t.hpp"
#include "i32x4_t.hpp"
#include "u32x4_t.hpp"
#include "mod.hpp"
#include <bit>
#include <cmath>
#include <cstdint>

namespace tiny_skia::wide {

static inline uint32_t f32_bits(float f) { return std::bit_cast<uint32_t>(f); }
static inline float f32_from_bits(uint32_t u) { return std::bit_cast<float>(u); }

f32x4 f32x4::floor() const {
    // scalar fallback as in Rust
    auto roundtrip = trunc_int().to_f32x4();
    auto mask = roundtrip.cmp_gt(*this); // 0xFFFFFFFF where roundtrip > self
    auto one = f32x4::splat(1.0f);
    auto zero = f32x4::splat(0.0f);
    return roundtrip - mask.blend(one, zero);
}

f32x4 f32x4::abs() const {
    uint32_t mask = 0x7FFFFFFFu;
    return f32x4({
        f32_from_bits(f32_bits(v[0]) & mask),
        f32_from_bits(f32_bits(v[1]) & mask),
        f32_from_bits(f32_bits(v[2]) & mask),
        f32_from_bits(f32_bits(v[3]) & mask),
    });
}

f32x4 f32x4::max(f32x4 rhs) const {
    return f32x4({
        FasterMinMax::max(v[0], rhs.v[0]),
        FasterMinMax::max(v[1], rhs.v[1]),
        FasterMinMax::max(v[2], rhs.v[2]),
        FasterMinMax::max(v[3], rhs.v[3]),
    });
}

f32x4 f32x4::min(f32x4 rhs) const {
    return f32x4({
        FasterMinMax::min(v[0], rhs.v[0]),
        FasterMinMax::min(v[1], rhs.v[1]),
        FasterMinMax::min(v[2], rhs.v[2]),
        FasterMinMax::min(v[3], rhs.v[3]),
    });
}

static inline float all_bits_f32() { return f32_from_bits(0xFFFFFFFFu); }

f32x4 f32x4::cmp_eq(f32x4 rhs) const {
    return f32x4({
        v[0] == rhs.v[0] ? all_bits_f32() : 0.0f,
        v[1] == rhs.v[1] ? all_bits_f32() : 0.0f,
        v[2] == rhs.v[2] ? all_bits_f32() : 0.0f,
        v[3] == rhs.v[3] ? all_bits_f32() : 0.0f,
    });
}

f32x4 f32x4::cmp_ne(f32x4 rhs) const {
    return f32x4({
        v[0] != rhs.v[0] ? all_bits_f32() : 0.0f,
        v[1] != rhs.v[1] ? all_bits_f32() : 0.0f,
        v[2] != rhs.v[2] ? all_bits_f32() : 0.0f,
        v[3] != rhs.v[3] ? all_bits_f32() : 0.0f,
    });
}

f32x4 f32x4::cmp_ge(f32x4 rhs) const {
    return f32x4({
        v[0] >= rhs.v[0] ? all_bits_f32() : 0.0f,
        v[1] >= rhs.v[1] ? all_bits_f32() : 0.0f,
        v[2] >= rhs.v[2] ? all_bits_f32() : 0.0f,
        v[3] >= rhs.v[3] ? all_bits_f32() : 0.0f,
    });
}

f32x4 f32x4::cmp_gt(f32x4 rhs) const {
    return f32x4({
        v[0] > rhs.v[0] ? all_bits_f32() : 0.0f,
        v[1] > rhs.v[1] ? all_bits_f32() : 0.0f,
        v[2] > rhs.v[2] ? all_bits_f32() : 0.0f,
        v[3] > rhs.v[3] ? all_bits_f32() : 0.0f,
    });
}

f32x4 f32x4::cmp_le(f32x4 rhs) const {
    return f32x4({
        v[0] <= rhs.v[0] ? all_bits_f32() : 0.0f,
        v[1] <= rhs.v[1] ? all_bits_f32() : 0.0f,
        v[2] <= rhs.v[2] ? all_bits_f32() : 0.0f,
        v[3] <= rhs.v[3] ? all_bits_f32() : 0.0f,
    });
}

f32x4 f32x4::cmp_lt(f32x4 rhs) const {
    return f32x4({
        v[0] < rhs.v[0] ? all_bits_f32() : 0.0f,
        v[1] < rhs.v[1] ? all_bits_f32() : 0.0f,
        v[2] < rhs.v[2] ? all_bits_f32() : 0.0f,
        v[3] < rhs.v[3] ? all_bits_f32() : 0.0f,
    });
}

f32x4 f32x4::blend(f32x4 t, f32x4 f) const {
    // self is mask
    return f32x4({
        f32_from_bits((f32_bits(f.v[0]) & ~f32_bits(v[0])) | (f32_bits(t.v[0]) & f32_bits(v[0]))),
        f32_from_bits((f32_bits(f.v[1]) & ~f32_bits(v[1])) | (f32_bits(t.v[1]) & f32_bits(v[1]))),
        f32_from_bits((f32_bits(f.v[2]) & ~f32_bits(v[2])) | (f32_bits(t.v[2]) & f32_bits(v[2]))),
        f32_from_bits((f32_bits(f.v[3]) & ~f32_bits(v[3])) | (f32_bits(t.v[3]) & f32_bits(v[3]))),
    });
}

f32x4 f32x4::round() const {
    // Scalar fallback port of Rust round() in f32x4_t.rs
    f32x4 to_int = f32x4::splat(1.0f / std::numeric_limits<float>::epsilon());
    u32x4 u({f32_bits(v[0]), f32_bits(v[1]), f32_bits(v[2]), f32_bits(v[3])});
    i32x4 e = i32x4({
        static_cast<int32_t>((u.v[0] >> 23) & 0xff),
        static_cast<int32_t>((u.v[1] >> 23) & 0xff),
        static_cast<int32_t>((u.v[2] >> 23) & 0xff),
        static_cast<int32_t>((u.v[3] >> 23) & 0xff),
    });

    i32x4 no_op_magic = i32x4::splat(0x7f + 23);
    f32x4 no_op_mask = std::bit_cast<f32x4>(e.cmp_gt(no_op_magic) | e.cmp_eq(no_op_magic));
    f32x4 no_op_val = *this;

    i32x4 zero_magic = i32x4::splat(0x7f - 1);
    f32x4 zero_mask = std::bit_cast<f32x4>(e.cmp_lt(zero_magic));
    f32x4 zero_val = (*this) * f32x4::splat(0.0f);

    i32x4 i_u({static_cast<int32_t>(u.v[0]), static_cast<int32_t>(u.v[1]), static_cast<int32_t>(u.v[2]), static_cast<int32_t>(u.v[3])});
    f32x4 neg_bit = std::bit_cast<f32x4>(i_u.cmp_lt(i32x4::splat(0)));
    f32x4 x = neg_bit.blend(-(*this), *this);
    f32x4 y = x + to_int - to_int - x;
    y = y.cmp_gt(f32x4::splat(0.5f)).blend(
        y + x - f32x4::splat(-1.0f),
        y.cmp_lt(f32x4::splat(-0.5f)).blend(y + x + f32x4::splat(1.0f), y + x)
    );
    y = neg_bit.blend(-y, y);

    return no_op_mask.blend(no_op_val, zero_mask.blend(zero_val, y));
}

i32x4 f32x4::round_int() const {
    f32x4 rounded = round();
    return i32x4({
        static_cast<int32_t>(rounded.v[0]),
        static_cast<int32_t>(rounded.v[1]),
        static_cast<int32_t>(rounded.v[2]),
        static_cast<int32_t>(rounded.v[3]),
    });
}

i32x4 f32x4::trunc_int() const {
    return i32x4({
        static_cast<int32_t>(v[0]),
        static_cast<int32_t>(v[1]),
        static_cast<int32_t>(v[2]),
        static_cast<int32_t>(v[3]),
    });
}

f32x4 f32x4::recip_fast() const {
    return f32x4({1.0f / v[0], 1.0f / v[1], 1.0f / v[2], 1.0f / v[3]});
}

f32x4 f32x4::recip_sqrt() const {
    return f32x4({
        1.0f / std::sqrt(v[0]),
        1.0f / std::sqrt(v[1]),
        1.0f / std::sqrt(v[2]),
        1.0f / std::sqrt(v[3]),
    });
}

f32x4 f32x4::sqrt() const {
    return f32x4({std::sqrt(v[0]), std::sqrt(v[1]), std::sqrt(v[2]), std::sqrt(v[3])});
}

f32x4 f32x4::operator+(f32x4 rhs) const { return f32x4({v[0]+rhs.v[0], v[1]+rhs.v[1], v[2]+rhs.v[2], v[3]+rhs.v[3]}); }
f32x4& f32x4::operator+=(f32x4 rhs) { *this = *this + rhs; return *this; }
f32x4 f32x4::operator-(f32x4 rhs) const { return f32x4({v[0]-rhs.v[0], v[1]-rhs.v[1], v[2]-rhs.v[2], v[3]-rhs.v[3]}); }
f32x4 f32x4::operator*(f32x4 rhs) const { return f32x4({v[0]*rhs.v[0], v[1]*rhs.v[1], v[2]*rhs.v[2], v[3]*rhs.v[3]}); }
f32x4& f32x4::operator*=(f32x4 rhs) { *this = *this * rhs; return *this; }
f32x4 f32x4::operator/(f32x4 rhs) const { return f32x4({v[0]/rhs.v[0], v[1]/rhs.v[1], v[2]/rhs.v[2], v[3]/rhs.v[3]}); }
f32x4 f32x4::operator&(f32x4 rhs) const {
    return f32x4({f32_from_bits(f32_bits(v[0])&f32_bits(rhs.v[0])), f32_from_bits(f32_bits(v[1])&f32_bits(rhs.v[1])), f32_from_bits(f32_bits(v[2])&f32_bits(rhs.v[2])), f32_from_bits(f32_bits(v[3])&f32_bits(rhs.v[3]))});
}
f32x4 f32x4::operator|(f32x4 rhs) const {
    return f32x4({f32_from_bits(f32_bits(v[0])|f32_bits(rhs.v[0])), f32_from_bits(f32_bits(v[1])|f32_bits(rhs.v[1])), f32_from_bits(f32_bits(v[2])|f32_bits(rhs.v[2])), f32_from_bits(f32_bits(v[3])|f32_bits(rhs.v[3]))});
}
f32x4 f32x4::operator^(f32x4 rhs) const {
    return f32x4({f32_from_bits(f32_bits(v[0])^f32_bits(rhs.v[0])), f32_from_bits(f32_bits(v[1])^f32_bits(rhs.v[1])), f32_from_bits(f32_bits(v[2])^f32_bits(rhs.v[2])), f32_from_bits(f32_bits(v[3])^f32_bits(rhs.v[3]))});
}
f32x4 f32x4::operator-() const { return f32x4({-v[0], -v[1], -v[2], -v[3]}); }
f32x4 f32x4::operator~() const {
    return f32x4({f32_from_bits(~f32_bits(v[0])), f32_from_bits(~f32_bits(v[1])), f32_from_bits(~f32_bits(v[2])), f32_from_bits(~f32_bits(v[3]))});
}
bool f32x4::operator==(const f32x4& rhs) const { return v == rhs.v; }

} // namespace tiny_skia::wide

