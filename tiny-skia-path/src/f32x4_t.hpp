// Port of tiny-skia-path/src/f32x4_t.rs

#pragma once

#include <array>
#include <algorithm>

namespace tiny_skia_path {

// 16-byte aligned, matching Rust's `#[repr(C, align(16))]`.
struct alignas(16) f32x4 {
    std::array<float, 4> v{0.0f, 0.0f, 0.0f, 0.0f};

    f32x4() = default;
    explicit f32x4(std::array<float, 4> a) : v(a) {}

    f32x4 max(f32x4 rhs) const {
        return f32x4(std::array<float,4>{
            std::max(v[0], rhs.v[0]),
            std::max(v[1], rhs.v[1]),
            std::max(v[2], rhs.v[2]),
            std::max(v[3], rhs.v[3]),
        });
    }

    f32x4 min(f32x4 rhs) const {
        return f32x4(std::array<float,4>{
            std::min(v[0], rhs.v[0]),
            std::min(v[1], rhs.v[1]),
            std::min(v[2], rhs.v[2]),
            std::min(v[3], rhs.v[3]),
        });
    }

    bool operator==(const f32x4&) const = default;

    f32x4 operator+(f32x4 rhs) const {
        return f32x4(std::array<float,4>{v[0]+rhs.v[0], v[1]+rhs.v[1], v[2]+rhs.v[2], v[3]+rhs.v[3]});
    }
    f32x4& operator+=(f32x4 rhs) { *this = *this + rhs; return *this; }
    f32x4 operator-(f32x4 rhs) const {
        return f32x4(std::array<float,4>{v[0]-rhs.v[0], v[1]-rhs.v[1], v[2]-rhs.v[2], v[3]-rhs.v[3]});
    }
    f32x4 operator*(f32x4 rhs) const {
        return f32x4(std::array<float,4>{v[0]*rhs.v[0], v[1]*rhs.v[1], v[2]*rhs.v[2], v[3]*rhs.v[3]});
    }
    f32x4& operator*=(f32x4 rhs) { *this = *this * rhs; return *this; }

    const float& operator[](size_t i) const { return v[i]; }
    float& operator[](size_t i) { return v[i]; }
};

} // namespace tiny_skia_path
