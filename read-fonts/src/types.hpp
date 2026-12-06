// Port of read-fonts-0.47.0/src/types.rs (the subset `usvg` text touches).
//
// `read-fonts` builds its scalar types on the `font-types` crate; the C++ port
// keeps only the wrappers whose semantics are observable through `usvg`, plus
// the fixed-point helpers the `glyf` scaler needs.
#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace read_fonts::types {

/// Port of `font_types::Tag` (a 4-byte big-endian identifier).
struct Tag {
    uint32_t value = 0;

    static constexpr Tag new_tag(const char (&b)[5]) {
        return Tag{(uint32_t(uint8_t(b[0])) << 24) | (uint32_t(uint8_t(b[1])) << 16) |
                   (uint32_t(uint8_t(b[2])) << 8) | uint32_t(uint8_t(b[3]))};
    }

    bool operator==(const Tag& o) const = default;
    bool operator<(const Tag& o) const { return value < o.value; }
    bool operator>(const Tag& o) const { return value > o.value; }
};

inline constexpr Tag NO_VARIATION_INDEX_MARKER = Tag::new_tag("noVI");

/// Port of `read_fonts::types::GlyphId` (a `u32`, not a `u16`).
struct GlyphId {
    uint32_t value = 0;

    constexpr uint32_t to_u32() const { return value; }
    constexpr uint16_t to_u16() const { return uint16_t(value); }

    /// Port of `GlyphId::new`.
    static constexpr GlyphId new_glyph(uint32_t v) { return GlyphId{v}; }

    bool operator==(const GlyphId& o) const = default;
    bool operator<(const GlyphId& o) const { return value < o.value; }
};

/// Port of `read_fonts::types::Point<T>`.
template <typename T>
struct Point {
    T x{};
    T y{};

    static constexpr Point new_point(T x, T y) { return Point{x, y}; }

    /// Port of `Point::map`.
    template <typename F>
    auto map(F f) const {
        return Point<decltype(f(x))>{f(x), f(y)};
    }

    Point operator+(const Point& o) const { return Point{T(x + o.x), T(y + o.y)}; }
    Point operator-(const Point& o) const { return Point{T(x - o.x), T(y - o.y)}; }
    Point operator*(T s) const { return Point{T(x * s), T(y * s)}; }

    bool operator==(const Point& o) const = default;
};

/// Port of `read_fonts::types::BoundingBox<T>`.
template <typename T>
struct BoundingBox {
    T x_min{};
    T y_min{};
    T x_max{};
    T y_max{};
};

} // namespace read_fonts::types
