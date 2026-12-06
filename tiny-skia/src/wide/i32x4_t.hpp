// Port of tiny-skia/src/wide/i32x4_t.rs

#pragma once

#include <array>
#include <cstdint>
#include <algorithm>

namespace tiny_skia::wide {

struct f32x4;

// Bodies live in the header because the Rust original marks every method
// `#[inline]`; see the note in u16x16_t.hpp. `to_f32x4` and
// `to_f32x4_bitcast` are the only exceptions: they need `f32x4` to be complete,
// while `f32x4` needs `i32x4` to be complete, so they stay in i32x4_t.cpp.
struct i32x4 {
    std::array<int32_t, 4> v{};

    i32x4() = default;
    explicit i32x4(std::array<int32_t, 4> a) : v(a) {}

    static i32x4 splat(int32_t n) { return i32x4({n, n, n, n}); }

    i32x4 blend(i32x4 t, i32x4 f) const {
        // `generic_bit_blend` lives in wide/mod.hpp, which includes this header
        // (in Rust `i32x4.rs` reaches it via `super::`). Writing the same
        // expression here avoids the include cycle.
        return i32x4({
            f.v[0] ^ ((f.v[0] ^ t.v[0]) & v[0]),
            f.v[1] ^ ((f.v[1] ^ t.v[1]) & v[1]),
            f.v[2] ^ ((f.v[2] ^ t.v[2]) & v[2]),
            f.v[3] ^ ((f.v[3] ^ t.v[3]) & v[3]),
        });
    }

    i32x4 cmp_eq(i32x4 rhs) const {
        return i32x4({
            v[0] == rhs.v[0] ? -1 : 0,
            v[1] == rhs.v[1] ? -1 : 0,
            v[2] == rhs.v[2] ? -1 : 0,
            v[3] == rhs.v[3] ? -1 : 0,
        });
    }

    i32x4 cmp_gt(i32x4 rhs) const {
        return i32x4({
            v[0] > rhs.v[0] ? -1 : 0,
            v[1] > rhs.v[1] ? -1 : 0,
            v[2] > rhs.v[2] ? -1 : 0,
            v[3] > rhs.v[3] ? -1 : 0,
        });
    }

    i32x4 cmp_lt(i32x4 rhs) const {
        return i32x4({
            v[0] < rhs.v[0] ? -1 : 0,
            v[1] < rhs.v[1] ? -1 : 0,
            v[2] < rhs.v[2] ? -1 : 0,
            v[3] < rhs.v[3] ? -1 : 0,
        });
    }

    f32x4 to_f32x4() const;
    f32x4 to_f32x4_bitcast() const;

    i32x4 operator+(i32x4 rhs) const {
        return i32x4({
            static_cast<int32_t>(static_cast<uint32_t>(v[0]) + static_cast<uint32_t>(rhs.v[0])),
            static_cast<int32_t>(static_cast<uint32_t>(v[1]) + static_cast<uint32_t>(rhs.v[1])),
            static_cast<int32_t>(static_cast<uint32_t>(v[2]) + static_cast<uint32_t>(rhs.v[2])),
            static_cast<int32_t>(static_cast<uint32_t>(v[3]) + static_cast<uint32_t>(rhs.v[3])),
        });
    }

    i32x4 operator&(i32x4 rhs) const {
        return i32x4({v[0] & rhs.v[0], v[1] & rhs.v[1], v[2] & rhs.v[2], v[3] & rhs.v[3]});
    }

    i32x4 operator|(i32x4 rhs) const {
        return i32x4({v[0] | rhs.v[0], v[1] | rhs.v[1], v[2] | rhs.v[2], v[3] | rhs.v[3]});
    }

    i32x4 operator^(i32x4 rhs) const {
        return i32x4({v[0] ^ rhs.v[0], v[1] ^ rhs.v[1], v[2] ^ rhs.v[2], v[3] ^ rhs.v[3]});
    }

    i32x4 operator*(i32x4 rhs) const {
        return i32x4({
            static_cast<int32_t>(static_cast<uint32_t>(v[0]) * static_cast<uint32_t>(rhs.v[0])),
            static_cast<int32_t>(static_cast<uint32_t>(v[1]) * static_cast<uint32_t>(rhs.v[1])),
            static_cast<int32_t>(static_cast<uint32_t>(v[2]) * static_cast<uint32_t>(rhs.v[2])),
            static_cast<int32_t>(static_cast<uint32_t>(v[3]) * static_cast<uint32_t>(rhs.v[3])),
        });
    }

    bool operator==(const i32x4&) const = default;
};

} // namespace tiny_skia::wide
