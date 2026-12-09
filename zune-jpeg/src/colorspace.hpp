// Port of the zune-core-0.5.1 pieces the JPEG decoder needs: `ColorSpace` and
// the subset of `DecoderOptions` that affects decoding output.
#pragma once

#include <cstddef>
#include <cstdint>

namespace zune_core {

/// Port of `ColorSpace`.
///
/// C++ deviation: `MultiBand(NonZeroU32)` and `Grayscale(u8)` carry a payload, so
/// they are modelled as a tag plus a `value` field.
struct ColorSpace {
    enum class Kind {
        RGB,
        RGBA,
        YCbCr,
        Luma,
        LumaA,
        YCCK,
        CMYK,
        BGR,
        BGRA,
        Unknown,
        ARGB,
        ARGBPre,
        MultiBand,
        Grayscale,
    };

    Kind kind = Kind::Unknown;
    uint32_t value = 0;

    static ColorSpace rgb() { return {Kind::RGB, 0}; }
    static ColorSpace rgba() { return {Kind::RGBA, 0}; }
    static ColorSpace ycbcr() { return {Kind::YCbCr, 0}; }
    static ColorSpace luma() { return {Kind::Luma, 0}; }
    static ColorSpace ycck() { return {Kind::YCCK, 0}; }
    static ColorSpace cmyk() { return {Kind::CMYK, 0}; }
    static ColorSpace unknown() { return {Kind::Unknown, 0}; }
    static ColorSpace multiband(uint32_t n) { return {Kind::MultiBand, n}; }

    /// Port of `ColorSpace::num_components`.
    uint8_t num_components() const {
        switch (kind) {
            case Kind::RGB:
            case Kind::BGR: return 3;
            case Kind::RGBA:
            case Kind::BGRA:
            case Kind::ARGB:
            case Kind::ARGBPre:
            case Kind::CMYK:
            case Kind::YCCK: return 4;
            case Kind::YCbCr: return 3;
            case Kind::Luma:
            case Kind::Grayscale: return 1;
            case Kind::LumaA: return 2;
            case Kind::MultiBand: return static_cast<uint8_t>(value);
            case Kind::Unknown: return 0;
        }
        return 0;
    }

    bool operator==(const ColorSpace& o) const {
        return kind == o.kind && value == o.value;
    }
    bool operator!=(const ColorSpace& o) const { return !(*this == o); }
};

/// Port of the `DecoderOptions` fields the decoder reads.
///
/// Rust's `DecoderOptions::default()` uses `fast_options()`, which enables every
/// intrinsic (`zune_use_unsafe: true`). This port has scalar kernels only; the
/// SIMD and scalar kernels are bit-identical in zune-jpeg (asserted by its own
/// tests, and confirmed here by decoding the corpus JPEG with
/// `DecoderOptions::default()` vs `new_safe()` and getting zero differing pixels),
/// so this does not change the output.
struct DecoderOptions {
    size_t max_width = 1 << 14;
    size_t max_height = 1 << 14;
    /// Port of `max_scans`: the artificial cap on progressive scans, which exists
    /// to stop a deliberately corrupt stream from looping. Rust's default is 100.
    size_t max_scans = 100;
    /// Whether the decoder should reject invalid images instead of tolerating them.
    bool strict_mode_flag = false;
    /// Requested output colourspace. `Unknown` means "use the input colourspace".
    ColorSpace out_colorspace = ColorSpace::unknown();

    static DecoderOptions make_default() { return DecoderOptions{}; }

    /// Port of `DecoderOptions::jpeg_set_out_colorspace`.
    DecoderOptions jpeg_set_out_colorspace(ColorSpace cs) const {
        DecoderOptions o = *this;
        o.out_colorspace = cs;
        return o;
    }

    /// Port of `DecoderOptions::max_width`.
    size_t max_width_get() const { return max_width; }
    /// Port of `DecoderOptions::max_height`.
    size_t max_height_get() const { return max_height; }
    /// Port of `DecoderOptions::jpeg_get_max_scans`.
    size_t jpeg_get_max_scans() const { return max_scans; }
    /// Port of `DecoderOptions::jpeg_set_max_scans`.
    DecoderOptions jpeg_set_max_scans(size_t scans) const {
        DecoderOptions o = *this;
        o.max_scans = scans;
        return o;
    }
    /// Port of `DecoderOptions::strict_mode`.
    bool strict_mode() const { return strict_mode_flag; }
    /// Port of `DecoderOptions::jpeg_get_out_colorspace`.
    ColorSpace jpeg_get_out_colorspace() const { return out_colorspace; }
};

} // namespace zune_core
