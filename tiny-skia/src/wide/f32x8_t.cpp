#include "f32x8_t.hpp"
#include "i32x8_t.hpp"
#include "u32x8_t.hpp"
#include <bit>
#include <cmath>
#include <limits>

namespace tiny_skia::wide {

static inline f32x8 f32x8_from_bits_u32x8(u32x8 u) { return std::bit_cast<f32x8>(u); }
static inline u32x8 u32x8_from_bits_f32x8(f32x8 f) { return std::bit_cast<u32x8>(f); }

f32x8 f32x8::floor() const {
    auto roundtrip = trunc_int().to_f32x8();
    return roundtrip - roundtrip.cmp_gt(*this).blend(f32x8::splat(1.0f), f32x8::splat(0.0f));
}
f32x8 f32x8::fract() const { return *this - floor(); }
f32x8 f32x8::normalize() const { return max(f32x8::splat(0.0f)).min(f32x8::splat(1.0f)); }
i32x8 f32x8::to_i32x8_bitcast() const { return std::bit_cast<i32x8>(*this); }
u32x8 f32x8::to_u32x8_bitcast() const { return std::bit_cast<u32x8>(*this); }

f32x8 f32x8::cmp_eq(f32x8 rhs) const { return f32x8(lo.cmp_eq(rhs.lo), hi.cmp_eq(rhs.hi)); }
f32x8 f32x8::cmp_ne(f32x8 rhs) const { return f32x8(lo.cmp_ne(rhs.lo), hi.cmp_ne(rhs.hi)); }
f32x8 f32x8::cmp_ge(f32x8 rhs) const { return f32x8(lo.cmp_ge(rhs.lo), hi.cmp_ge(rhs.hi)); }
f32x8 f32x8::cmp_gt(f32x8 rhs) const { return f32x8(lo.cmp_gt(rhs.lo), hi.cmp_gt(rhs.hi)); }
f32x8 f32x8::cmp_le(f32x8 rhs) const { return f32x8(lo.cmp_le(rhs.lo), hi.cmp_le(rhs.hi)); }
f32x8 f32x8::cmp_lt(f32x8 rhs) const { return f32x8(lo.cmp_lt(rhs.lo), hi.cmp_lt(rhs.hi)); }

f32x8 f32x8::blend(f32x8 t, f32x8 f) const { return f32x8(lo.blend(t.lo, f.lo), hi.blend(t.hi, f.hi)); }

f32x8 f32x8::abs() const {
    auto non_sign_bits = f32x8::splat(std::bit_cast<float>(uint32_t(0x7FFFFFFFu)));
    return (*this) & non_sign_bits;
}
f32x8 f32x8::max(f32x8 rhs) const { return f32x8(lo.max(rhs.lo), hi.max(rhs.hi)); }
f32x8 f32x8::min(f32x8 rhs) const { return f32x8(lo.min(rhs.lo), hi.min(rhs.hi)); }

f32x8 f32x8::is_finite() const {
    auto shifted_exp_mask = u32x8::splat(0xFF000000u);
    auto u = to_u32x8_bitcast();
    auto shift_u = u.shl(1);
    auto out = ~((shift_u & shifted_exp_mask).cmp_eq(shifted_exp_mask));
    return std::bit_cast<f32x8>(out);
}

f32x8 f32x8::round() const { return f32x8(lo.round(), hi.round()); }
i32x8 f32x8::round_int() const { return i32x8(lo.round_int(), hi.round_int()); }
i32x8 f32x8::trunc_int() const { return i32x8(lo.trunc_int(), hi.trunc_int()); }
f32x8 f32x8::recip_fast() const { return f32x8(lo.recip_fast(), hi.recip_fast()); }
f32x8 f32x8::recip_sqrt() const { return f32x8(lo.recip_sqrt(), hi.recip_sqrt()); }
f32x8 f32x8::sqrt() const { return f32x8(lo.sqrt(), hi.sqrt()); }

f32x8 f32x8::powf(float exp) const {
    auto x = *this;
    auto e = x.to_i32x8_bitcast().to_f32x8() * f32x8::splat(1.0f / static_cast<float>(1 << 23));
    auto m = ((x.to_u32x8_bitcast() & u32x8::splat(0x007fffffu)) | u32x8::splat(0x3f000000u)).to_f32x8_bitcast();

    auto log2_x = e
        - f32x8::splat(124.225514990f)
        - f32x8::splat(1.498030302f) * m
        - f32x8::splat(1.725879990f) / (f32x8::splat(0.3520887068f) + m);

    auto xx = log2_x * f32x8::splat(exp);
    auto f = xx - xx.floor();

    auto a = xx + f32x8::splat(121.274057500f);
    a = a - f * f32x8::splat(1.490129070f);
    a += f32x8::splat(27.728023300f) / (f32x8::splat(4.84252568f) - f);
    a *= f32x8::splat(static_cast<float>(1 << 23));

    auto inf_bits = f32x8::splat(std::bit_cast<float>(std::bit_cast<uint32_t>(std::numeric_limits<float>::infinity())));

    auto xr = a.max(f32x8::splat(0.0f)).min(inf_bits).round_int().to_f32x8_bitcast();

    auto skip = (*this).cmp_eq(f32x8::splat(0.0f)) | (*this).cmp_eq(f32x8::splat(1.0f));
    return skip.blend(*this, xr);
}

f32x8 f32x8::operator+(f32x8 rhs) const { return f32x8(lo + rhs.lo, hi + rhs.hi); }
f32x8& f32x8::operator+=(f32x8 rhs) { *this = *this + rhs; return *this; }
f32x8 f32x8::operator-(f32x8 rhs) const { return f32x8(lo - rhs.lo, hi - rhs.hi); }
f32x8 f32x8::operator*(f32x8 rhs) const { return f32x8(lo * rhs.lo, hi * rhs.hi); }
f32x8& f32x8::operator*=(f32x8 rhs) { *this = *this * rhs; return *this; }
f32x8 f32x8::operator/(f32x8 rhs) const { return f32x8(lo / rhs.lo, hi / rhs.hi); }
f32x8 f32x8::operator&(f32x8 rhs) const { return f32x8(lo & rhs.lo, hi & rhs.hi); }
f32x8 f32x8::operator|(f32x8 rhs) const { return f32x8(lo | rhs.lo, hi | rhs.hi); }
f32x8 f32x8::operator^(f32x8 rhs) const { return f32x8(lo ^ rhs.lo, hi ^ rhs.hi); }
f32x8 f32x8::operator-() const { return f32x8::splat(0.0f) - *this; }
f32x8 f32x8::operator~() const { return f32x8(~lo, ~hi); }
bool f32x8::operator==(const f32x8& rhs) const { return lo == rhs.lo && hi == rhs.hi; }

} // namespace tiny_skia::wide

