#include "i32x4_t.hpp"
#include "f32x4_t.hpp"
#include "mod.hpp"
#include <bit>

namespace tiny_skia::wide {

i32x4 i32x4::blend(i32x4 t, i32x4 f) const {
    return i32x4({
        generic_bit_blend<int32_t>(v[0], t.v[0], f.v[0]),
        generic_bit_blend<int32_t>(v[1], t.v[1], f.v[1]),
        generic_bit_blend<int32_t>(v[2], t.v[2], f.v[2]),
        generic_bit_blend<int32_t>(v[3], t.v[3], f.v[3]),
    });
}

i32x4 i32x4::cmp_eq(i32x4 rhs) const {
    return i32x4({
        v[0] == rhs.v[0] ? -1 : 0,
        v[1] == rhs.v[1] ? -1 : 0,
        v[2] == rhs.v[2] ? -1 : 0,
        v[3] == rhs.v[3] ? -1 : 0,
    });
}

i32x4 i32x4::cmp_gt(i32x4 rhs) const {
    return i32x4({
        v[0] > rhs.v[0] ? -1 : 0,
        v[1] > rhs.v[1] ? -1 : 0,
        v[2] > rhs.v[2] ? -1 : 0,
        v[3] > rhs.v[3] ? -1 : 0,
    });
}

i32x4 i32x4::cmp_lt(i32x4 rhs) const {
    return i32x4({
        v[0] < rhs.v[0] ? -1 : 0,
        v[1] < rhs.v[1] ? -1 : 0,
        v[2] < rhs.v[2] ? -1 : 0,
        v[3] < rhs.v[3] ? -1 : 0,
    });
}

f32x4 i32x4::to_f32x4() const {
    return f32x4({
        static_cast<float>(v[0]),
        static_cast<float>(v[1]),
        static_cast<float>(v[2]),
        static_cast<float>(v[3]),
    });
}

f32x4 i32x4::to_f32x4_bitcast() const {
    return std::bit_cast<f32x4>(*this);
}

i32x4 i32x4::operator+(i32x4 rhs) const {
    return i32x4({
        static_cast<int32_t>(static_cast<uint32_t>(v[0]) + static_cast<uint32_t>(rhs.v[0])),
        static_cast<int32_t>(static_cast<uint32_t>(v[1]) + static_cast<uint32_t>(rhs.v[1])),
        static_cast<int32_t>(static_cast<uint32_t>(v[2]) + static_cast<uint32_t>(rhs.v[2])),
        static_cast<int32_t>(static_cast<uint32_t>(v[3]) + static_cast<uint32_t>(rhs.v[3])),
    });
}

i32x4 i32x4::operator&(i32x4 rhs) const {
    return i32x4({v[0] & rhs.v[0], v[1] & rhs.v[1], v[2] & rhs.v[2], v[3] & rhs.v[3]});
}

i32x4 i32x4::operator|(i32x4 rhs) const {
    return i32x4({v[0] | rhs.v[0], v[1] | rhs.v[1], v[2] | rhs.v[2], v[3] | rhs.v[3]});
}

i32x4 i32x4::operator^(i32x4 rhs) const {
    return i32x4({v[0] ^ rhs.v[0], v[1] ^ rhs.v[1], v[2] ^ rhs.v[2], v[3] ^ rhs.v[3]});
}

i32x4 i32x4::operator*(i32x4 rhs) const {
    return i32x4({
        static_cast<int32_t>(static_cast<uint32_t>(v[0]) * static_cast<uint32_t>(rhs.v[0])),
        static_cast<int32_t>(static_cast<uint32_t>(v[1]) * static_cast<uint32_t>(rhs.v[1])),
        static_cast<int32_t>(static_cast<uint32_t>(v[2]) * static_cast<uint32_t>(rhs.v[2])),
        static_cast<int32_t>(static_cast<uint32_t>(v[3]) * static_cast<uint32_t>(rhs.v[3])),
    });
}

} // namespace tiny_skia::wide

