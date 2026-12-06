#include "f32x8_t.hpp"
#include "i32x8_t.hpp"
#include "u32x8_t.hpp"
#include <bit>
#include <cmath>
#include <limits>

namespace tiny_skia::wide {

// Only the operations that need `i32x8`/`u32x8` to be complete live here;
// everything else is inline in the header, as in Rust. See f32x8_t.hpp.

i32x8 f32x8::to_i32x8_bitcast() const { return std::bit_cast<i32x8>(*this); }
u32x8 f32x8::to_u32x8_bitcast() const { return std::bit_cast<u32x8>(*this); }

f32x8 f32x8::is_finite() const {
    auto shifted_exp_mask = u32x8::splat(0xFF000000u);
    auto u = to_u32x8_bitcast();
    auto shift_u = u.shl(1);
    auto out = ~((shift_u & shifted_exp_mask).cmp_eq(shifted_exp_mask));
    return std::bit_cast<f32x8>(out);
}

i32x8 f32x8::round_int() const { return i32x8(lo.round_int(), hi.round_int()); }
i32x8 f32x8::trunc_int() const { return i32x8(lo.trunc_int(), hi.trunc_int()); }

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

} // namespace tiny_skia::wide
