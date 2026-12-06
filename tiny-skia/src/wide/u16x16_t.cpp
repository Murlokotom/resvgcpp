#include "u16x16_t.hpp"

namespace tiny_skia::wide {

u16x16 u16x16::splat(uint16_t n) {
    u16x16 r;
    for (int i = 0; i < 16; ++i) r.v[i] = n;
    return r;
}

u16x16 u16x16::min(const u16x16& rhs) const {
    u16x16 r;
    for (int i = 0; i < 16; ++i) r.v[i] = std::min(v[i], rhs.v[i]);
    return r;
}

u16x16 u16x16::max(const u16x16& rhs) const {
    u16x16 r;
    for (int i = 0; i < 16; ++i) r.v[i] = std::max(v[i], rhs.v[i]);
    return r;
}

u16x16 u16x16::cmp_le(const u16x16& rhs) const {
    u16x16 r;
    for (int i = 0; i < 16; ++i) r.v[i] = v[i] <= rhs.v[i] ? uint16_t(0xFFFF) : uint16_t(0);
    return r;
}

u16x16 u16x16::blend(u16x16 t, u16x16 e) const {
    return (t & *this) | (e & ~(*this));
}

u16x16 u16x16::operator+(u16x16 rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] + rhs.v[i]); return r;
}
u16x16 u16x16::operator-(u16x16 rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] - rhs.v[i]); return r;
}
u16x16 u16x16::operator*(u16x16 rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] * rhs.v[i]); return r;
}
u16x16 u16x16::operator/(u16x16 rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] / rhs.v[i]); return r;
}
u16x16 u16x16::operator&(u16x16 rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] & rhs.v[i]); return r;
}
u16x16 u16x16::operator|(u16x16 rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] | rhs.v[i]); return r;
}
u16x16 u16x16::operator~() const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(~v[i]); return r;
}
u16x16 u16x16::operator>>(int rhs) const {
    u16x16 r; for (int i=0;i<16;++i) r.v[i] = uint16_t(v[i] >> rhs); return r;
}

} // namespace tiny_skia::wide

