// Port of tiny-skia-path/src/lib.rs
//
// Copyright 2006 The Android Open Source Project
// Copyright 2020 Yevhenii Reizner
//
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

/*
Rust source (tiny-skia-path/src/lib.rs): see rust-libs/tiny-skia-path/path/src/lib.rs
(kept as reference; full source preserved in lib.cpp comment block per porting rules)
*/

#pragma once

#include <cstdint>
#include <cmath>
#include <utility>
#include <optional>
#include <algorithm>

#include "scalar.hpp"

namespace tiny_skia_path {

struct f32x2;

// type LengthU32 = core::num::NonZeroU32;
struct LengthU32 {
    uint32_t n = 0;
    static std::optional<LengthU32> new_(uint32_t v) {
        if (v == 0) return std::nullopt;
        return LengthU32{v};
    }
    uint32_t get() const { return n; }
    bool operator==(const LengthU32&) const = default;
};

struct Point {
    float x = 0.0f;
    float y = 0.0f;

    static Point from_xy(float x, float y) { return Point{x, y}; }

    static Point zero() { return Point{0.0f, 0.0f}; }

    static Point from_f32x2(const f32x2& r);

    f32x2 to_f32x2() const;

    bool is_zero() const { return x == 0.0f && y == 0.0f; }

    bool is_finite() const { return std::isfinite(x * y); }

    bool almost_equal(Point other) const { return !(*this - other).can_normalize(); }

    bool equals_within_tolerance(Point other, float tolerance) const {
        return scalar::is_nearly_zero_within_tolerance(x - other.x, tolerance)
            && scalar::is_nearly_zero_within_tolerance(y - other.y, tolerance);
    }

    bool can_normalize() const {
        return std::isfinite(x) && std::isfinite(y) && (x != 0.0f || y != 0.0f);
    }

    float length() const {
        float mag2 = x * x + y * y;
        if (std::isfinite(mag2)) {
            return std::sqrt(mag2);
        } else {
            double xx = static_cast<double>(x);
            double yy = static_cast<double>(y);
            return static_cast<float>(std::sqrt(xx * xx + yy * yy));
        }
    }

    bool set_length_from(float x, float y, float length, std::optional<float>* orig_length = nullptr);

    bool normalize() { return set_length_from(x, y, 1.0f); }

    bool set_normalize(float x, float y) { return set_length_from(x, y, 1.0f); }

    bool set_length(float length) { return set_length_from(x, y, length); }

    float distance(Point other) const { return (*this - other).length(); }

    float dot(Point other) const { return x * other.x + y * other.y; }

    float cross(Point other) const { return x * other.y - y * other.x; }

    float distance_to_sqd(Point pt) const {
        float dx = x - pt.x;
        float dy = y - pt.y;
        return dx * dx + dy * dy;
    }

    float length_sqd() const { return dot(*this); }

    void scale(float s) { x *= s; y *= s; }

    Point scaled(float s) const { return Point::from_xy(x * s, y * s); }

    void swap_coords() { std::swap(x, y); }

    void rotate_cw() { swap_coords(); x = -x; }

    void rotate_ccw() { swap_coords(); y = -y; }

    bool operator==(const Point&) const = default;

    Point operator-() const { return Point{-x, -y}; }
    Point operator+(Point other) const { return Point::from_xy(x + other.x, y + other.y); }
    Point operator-(Point other) const { return Point::from_xy(x - other.x, y - other.y); }
    Point operator*(Point other) const { return Point::from_xy(x * other.x, y * other.y); }
    Point& operator+=(Point other) { x += other.x; y += other.y; return *this; }
    Point& operator-=(Point other) { x -= other.x; y -= other.y; return *this; }
    Point& operator*=(Point other) { x *= other.x; y *= other.y; return *this; }
};

} // namespace tiny_skia_path
