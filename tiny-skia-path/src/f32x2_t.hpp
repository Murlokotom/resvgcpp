// Port of tiny-skia-path/src/f32x2_t.rs

#pragma once

#include <array>
#include <cmath>
#include <algorithm>

namespace tiny_skia_path {

struct f32x2 {
    std::array<float, 2> v{0.0f, 0.0f};

    f32x2() = default;
    explicit f32x2(std::array<float, 2> a) : v(a) {}

    static f32x2 new_(float a, float b) { return f32x2(std::array<float,2>{a,b}); }

    static f32x2 splat(float x) { return f32x2(std::array<float,2>{x,x}); }

    f32x2 abs() const { return f32x2(std::array<float,2>{std::fabs(x()), std::fabs(y())}); }

    static float pmax(float a, float b) { return (a < b) ? b : a; }
    static float pmin(float a, float b) { return (b < a) ? b : a; }

    f32x2 min(f32x2 other) const { return f32x2(std::array<float,2>{pmin(x(), other.x()), pmin(y(), other.y())}); }

    f32x2 max(f32x2 other) const { return f32x2(std::array<float,2>{pmax(x(), other.x()), pmax(y(), other.y())}); }

    float max_component() const { return pmax(x(), y()); }

    float x() const { return v[0]; }
    float y() const { return v[1]; }

    bool operator==(const f32x2&) const = default;

    f32x2 operator+(f32x2 other) const { return f32x2(std::array<float,2>{x()+other.x(), y()+other.y()}); }
    f32x2 operator-(f32x2 other) const { return f32x2(std::array<float,2>{x()-other.x(), y()-other.y()}); }
    f32x2 operator*(f32x2 other) const { return f32x2(std::array<float,2>{x()*other.x(), y()*other.y()}); }
    f32x2 operator/(f32x2 other) const { return f32x2(std::array<float,2>{x()/other.x(), y()/other.y()}); }
};

} // namespace tiny_skia_path
