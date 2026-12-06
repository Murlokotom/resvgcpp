// Port of font-types-0.12.7/src/version.rs
//
// `Version16Dot16` packs major/minor as `major << 16 | minor << 12`, so a minor
// version above 9 is clamped when constructed. `MajorMinor` is the plain pair
// most tables store. Both are only compared through `compatible`, which means
// "same major, minor >= other minor".
#pragma once

#include <cstdint>
#include <utility>

namespace font_types {

/// Port of `Version16Dot16`.
struct Version16Dot16 {
    uint32_t value = 0;

    /// Port of `Version16Dot16::new`. The minor part is clamped to `0..=9`.
    static constexpr Version16Dot16 new_version(uint16_t major, uint16_t minor) {
        const uint16_t m = minor > 9 ? 9 : minor;
        return Version16Dot16{(uint32_t(major) << 16) | (uint32_t(m) << 12)};
    }

    /// Port of `Version16Dot16::from_bits` (the raw scalar value).
    static constexpr Version16Dot16 from_bits(uint32_t bits) { return Version16Dot16{bits}; }

    /// Port of `to_major_minor`.
    constexpr std::pair<uint16_t, uint16_t> to_major_minor() const {
        return {uint16_t(value >> 16), uint16_t((value & 0xFFFF) >> 12)};
    }

    /// Port of `Compatible for Version16Dot16`.
    constexpr bool compatible(const Version16Dot16& other) const {
        const auto [sm, sn] = to_major_minor();
        const auto [om, on] = other.to_major_minor();
        return sm == om && sn >= on;
    }

    constexpr bool operator==(const Version16Dot16& o) const { return value == o.value; }
};

// Rust declares the named versions inside the `impl` block; C++ needs the type
// complete first, so they are defined just after it.
namespace versions {
inline constexpr Version16Dot16 VERSION_0_5 = Version16Dot16::new_version(0, 5);
inline constexpr Version16Dot16 VERSION_1_0 = Version16Dot16::new_version(1, 0);
inline constexpr Version16Dot16 VERSION_1_1 = Version16Dot16::new_version(1, 1);
inline constexpr Version16Dot16 VERSION_2_0 = Version16Dot16::new_version(2, 0);
inline constexpr Version16Dot16 VERSION_2_5 = Version16Dot16::new_version(2, 5);
inline constexpr Version16Dot16 VERSION_3_0 = Version16Dot16::new_version(3, 0);
} // namespace versions

/// Port of `MajorMinor`.
struct MajorMinor {
    uint16_t major = 0;
    uint16_t minor = 0;

    static constexpr MajorMinor new_version(uint16_t major, uint16_t minor) {
        return MajorMinor{major, minor};
    }

    /// Port of `Compatible for MajorMinor`.
    constexpr bool compatible(const MajorMinor& other) const {
        return major == other.major && minor >= other.minor;
    }

    constexpr bool operator==(const MajorMinor& o) const {
        return major == o.major && minor == o.minor;
    }
};

/// Port of `Compatible<(u16, u16)> for Version16Dot16`.
inline constexpr bool compatible(const Version16Dot16& v, uint16_t major, uint16_t minor) {
    return v.compatible(Version16Dot16::new_version(major, minor));
}

/// Port of `Compatible for u16`: `self >= other`.
inline constexpr bool compatible(uint16_t self, uint16_t other) { return self >= other; }

} // namespace font_types
