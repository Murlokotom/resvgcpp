// Port of filtra_types/src/primitive/mod.rs

#pragma once

#include "../color.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace filtra_types {

// --- primitive/blend.rs -----------------------------------------------------

/// A blend mode from Compositing and Blending Level 1.
enum class BlendMode {
    Normal,
    Multiply,
    Screen,
    Overlay,
    Darken,
    Lighten,
    ColorDodge,
    ColorBurn,
    HardLight,
    SoftLight,
    Difference,
    Exclusion,
    Hue,
    Saturation,
    Color,
    Luminosity,
};

/// The keyword of the mode in the `mode` attribute and in CSS.
constexpr const char* blend_mode_keyword(BlendMode m) {
    switch (m) {
        case BlendMode::Normal: return "normal";
        case BlendMode::Multiply: return "multiply";
        case BlendMode::Screen: return "screen";
        case BlendMode::Overlay: return "overlay";
        case BlendMode::Darken: return "darken";
        case BlendMode::Lighten: return "lighten";
        case BlendMode::ColorDodge: return "color-dodge";
        case BlendMode::ColorBurn: return "color-burn";
        case BlendMode::HardLight: return "hard-light";
        case BlendMode::SoftLight: return "soft-light";
        case BlendMode::Difference: return "difference";
        case BlendMode::Exclusion: return "exclusion";
        case BlendMode::Hue: return "hue";
        case BlendMode::Saturation: return "saturation";
        case BlendMode::Color: return "color";
        case BlendMode::Luminosity: return "luminosity";
    }
    return "normal";
}

/// Blends the first input (the source) onto the second (the backdrop) (`feBlend`).
struct Blend {
    BlendMode mode = BlendMode::Normal;
    /// The `no-composite` attribute.
    bool no_composite = false;
    bool operator==(const Blend&) const = default;
};

// --- primitive/color_matrix.rs ----------------------------------------------

/// Transforms the unpremultiplied color of each pixel with a matrix (`feColorMatrix`).
struct ColorMatrix {
    /// A 5x4 matrix in row-major order, applied to `[R, G, B, A, 1]`.
    struct Matrix { std::array<float, 20> values; };
    struct Saturate { float value; };
    struct HueRotate { float angle; };
    struct LuminanceToAlpha {};

    std::variant<Matrix, Saturate, HueRotate, LuminanceToAlpha> v = Matrix{IDENTITY};

    /// The identity matrix.
    static constexpr std::array<float, 20> IDENTITY = {
        1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
    };

    bool operator==(const ColorMatrix&) const = default;
};

// --- primitive/component_transfer.rs ----------------------------------------

/// A function remapping a component in `[0, 1]` (`feFuncR`, `feFuncG`, `feFuncB`, `feFuncA`).
struct TransferFunction {
    struct Identity {};
    /// Interpolates linearly between values spread evenly over `[0, 1]`; empty means identity.
    struct Table { std::vector<float> values; };
    /// A step function with one step per value, spread evenly over `[0, 1]`.
    struct Discrete { std::vector<float> values; };
    /// `slope * C + intercept`.
    struct Linear { float slope = 1.0f; float intercept = 0.0f; };
    /// `amplitude * pow(C, exponent) + offset`.
    struct Gamma { float amplitude = 1.0f; float exponent = 1.0f; float offset = 0.0f; };

    std::variant<Identity, Table, Discrete, Linear, Gamma> v = Identity{};

    bool operator==(const TransferFunction&) const = default;
};

/// Remaps each unpremultiplied color and alpha component (`feComponentTransfer`).
struct ComponentTransfer {
    TransferFunction red;
    TransferFunction green;
    TransferFunction blue;
    TransferFunction alpha;

    bool operator==(const ComponentTransfer&) const = default;
};

// --- primitive/composite.rs -------------------------------------------------

/// The operator of a `feComposite`.
struct CompositeOperator {
    enum class Kind { Over, In, Out, Atop, Xor, Lighter, Arithmetic };

    Kind kind = Kind::Over;
    /// Porter-Duff `k1 * i1 * i2 + k2 * i1 + k3 * i2 + k4` per channel.
    float k1 = 0.0f, k2 = 0.0f, k3 = 0.0f, k4 = 0.0f;

    static CompositeOperator over() { return {}; }
    static CompositeOperator arithmetic(float k1, float k2, float k3, float k4) {
        return {Kind::Arithmetic, k1, k2, k3, k4};
    }
    bool operator==(const CompositeOperator&) const = default;
};

/// Composites the first input (the source) onto the second (the destination) (`feComposite`).
struct Composite {
    CompositeOperator op;
    bool operator==(const Composite&) const = default;
};

// --- primitive/convolve_matrix.rs -------------------------------------------

/// How an input is extended beyond its borders (`edgeMode`).
enum class EdgeMode {
    /// Repeat the color values at the nearest edge.
    Duplicate,
    /// Take the color values from the opposite edge.
    Wrap,
    /// Take the color values mirrored across the edge.
    Mirror,
    /// Extend with transparent black.
    None,
};

/// Combines each pixel with its neighbors using a convolution kernel (`feConvolveMatrix`).
struct ConvolveMatrix {
    /// The number of kernel columns.
    uint32_t order_x = 3;
    /// The number of kernel rows.
    uint32_t order_y = 3;
    /// The kernel values in row-major order.
    std::vector<float> kernel;
    /// The divisor. `None` means the sum of the kernel values.
    std::optional<float> divisor;
    /// The value added to each component after dividing.
    float bias = 0.0f;
    /// The kernel column over the target pixel. `None` means `order_x / 2`.
    std::optional<int32_t> target_x;
    /// The kernel row over the target pixel. `None` means `order_y / 2`.
    std::optional<int32_t> target_y;
    /// How the input is extended beyond its borders.
    EdgeMode edge_mode = EdgeMode::Duplicate;
    /// The distance between kernel cells as `(dx, dy)`. `None` means one pixel.
    std::optional<std::pair<float, float>> kernel_unit_length;
    /// Whether alpha is left unchanged.
    bool preserve_alpha = false;

    bool operator==(const ConvolveMatrix&) const = default;
};

// --- primitive/displacement_map.rs ------------------------------------------

/// A color or alpha channel of an image.
enum class ColorChannel {
    R,
    G,
    B,
    /// Default.
    A,
};

/// Moves the pixels of the first input by channel values of the second (`feDisplacementMap`).
struct DisplacementMap {
    /// The displacement scale.
    float scale = 0.0f;
    /// The channel of the second input moving pixels along x.
    ColorChannel x_channel = ColorChannel::A;
    /// The channel of the second input moving pixels along y.
    ColorChannel y_channel = ColorChannel::A;

    bool operator==(const DisplacementMap&) const = default;
};

// --- primitive/drop_shadow.rs -----------------------------------------------

/// Draws a blurred, offset and colored copy of the input's alpha beneath it (`feDropShadow`).
struct DropShadow {
    /// The offset along the x-axis.
    float dx = 2.0f;
    /// The offset along the y-axis.
    float dy = 2.0f;
    /// The blur's standard deviation along the x-axis.
    float std_dev_x = 2.0f;
    /// The blur's standard deviation along the y-axis.
    float std_dev_y = 2.0f;
    /// The `flood-color` property.
    Color color = Color::black();
    /// The `flood-opacity` property.
    float opacity = 1.0f;

    bool operator==(const DropShadow&) const = default;
};

// --- primitive/flood.rs -----------------------------------------------------

/// Fills the filter primitive subregion with a color (`feFlood`).
struct Flood {
    /// The `flood-color` property.
    Color color = Color::black();
    /// The `flood-opacity` property.
    float opacity = 1.0f;

    bool operator==(const Flood&) const = default;
};

// --- primitive/gaussian_blur.rs ---------------------------------------------

/// Blurs the input with a Gaussian kernel (`feGaussianBlur`).
struct GaussianBlur {
    /// The standard deviation along the x-axis.
    float std_dev_x = 0.0f;
    /// The standard deviation along the y-axis.
    float std_dev_y = 0.0f;
    /// How the input is extended beyond its borders.
    EdgeMode edge_mode = EdgeMode::None;

    bool operator==(const GaussianBlur&) const = default;
};

// --- primitive/offset.rs ----------------------------------------------------

/// Moves the input (`feOffset`).
struct Offset {
    /// The offset along the x-axis.
    float dx = 0.0f;
    /// The offset along the y-axis.
    float dy = 0.0f;

    bool operator==(const Offset&) const = default;
};

// --- primitive/light_source.rs ----------------------------------------------

/// An infinitely distant light (`feDistantLight`).
struct DistantLight {
    /// The direction in the XY plane in degrees, clockwise from the x-axis.
    float azimuth = 0.0f;
    /// The direction from the XY plane towards the z-axis in degrees.
    float elevation = 0.0f;
    bool operator==(const DistantLight&) const = default;
};

/// A positional light (`fePointLight`).
struct PointLight {
    float x = 0.0f;
    float y = 0.0f;
    /// The z position, with positive z pointing towards the viewer.
    float z = 0.0f;
    bool operator==(const PointLight&) const = default;
};

/// A positional light projecting a cone (`feSpotLight`).
struct SpotLight {
    float x = 0.0f;
    float y = 0.0f;
    /// The z position, with positive z pointing towards the viewer.
    float z = 0.0f;
    float points_at_x = 0.0f;
    float points_at_y = 0.0f;
    float points_at_z = 0.0f;
    /// The exponent controlling how focused the light is.
    float specular_exponent = 1.0f;
    /// The cone's half-angle in degrees. `None` means no cone.
    std::optional<float> limiting_cone_angle;
    bool operator==(const SpotLight&) const = default;
};

/// The light source of a lighting primitive.
using LightSource = std::variant<DistantLight, PointLight, SpotLight>;

// --- primitive/diffuse_lighting.rs ------------------------------------------

/// Lights the input's alpha as a bump map with a diffuse term (`feDiffuseLighting`).
struct DiffuseLighting {
    /// The surface height where the input alpha is 1.
    float surface_scale = 1.0f;
    /// The diffuse lighting constant `kd`.
    float diffuse_constant = 1.0f;
    /// The distance between normal samples as `(dx, dy)`. `None` means one pixel.
    std::optional<std::pair<float, float>> kernel_unit_length;
    /// The `lighting-color` property.
    Color lighting_color = Color::white();
    /// The light source.
    LightSource light_source = DistantLight{};

    bool operator==(const DiffuseLighting&) const = default;
};

// --- primitive/specular_lighting.rs -----------------------------------------

/// Lights the input's alpha as a bump map with a specular term (`feSpecularLighting`).
struct SpecularLighting {
    /// The surface height where the input alpha is 1.
    float surface_scale = 1.0f;
    /// The specular lighting constant `ks`.
    float specular_constant = 1.0f;
    /// The exponent of the specular term; larger is shinier.
    float specular_exponent = 1.0f;
    /// The distance between normal samples as `(dx, dy)`. `None` means one pixel.
    std::optional<std::pair<float, float>> kernel_unit_length;
    /// The `lighting-color` property.
    Color lighting_color = Color::white();
    /// The light source.
    LightSource light_source = DistantLight{};

    bool operator==(const SpecularLighting&) const = default;
};

// --- primitive/merge.rs -----------------------------------------------------

/// Stacks its inputs with source-over, the first input at the bottom (`feMerge`).
struct Merge {
    bool operator==(const Merge&) const = default;
};

// --- primitive/morphology.rs ------------------------------------------------

/// Whether a `feMorphology` thins or fattens the input.
enum class MorphologyOperator {
    /// The component-wise minimum over the kernel.
    Erode,
    /// The component-wise maximum over the kernel.
    Dilate,
};

/// Thins or fattens the input (`feMorphology`).
struct Morphology {
    /// Whether to erode or dilate.
    MorphologyOperator op = MorphologyOperator::Erode;
    /// The kernel radius along the x-axis.
    float radius_x = 0.0f;
    /// The kernel radius along the y-axis.
    float radius_y = 0.0f;

    bool operator==(const Morphology&) const = default;
};

// --- primitive/tile.rs ------------------------------------------------------

/// Fills the subregion by repeating the input's subregion (`feTile`).
struct Tile {
    bool operator==(const Tile&) const = default;
};

// --- primitive/turbulence.rs ------------------------------------------------

/// The noise function of a `feTurbulence`.
enum class TurbulenceType {
    /// The sum of the noise octaves.
    FractalNoise,
    /// The sum of the absolute values of the noise octaves.
    Turbulence,
};

/// Generates Perlin turbulence (`feTurbulence`).
struct Turbulence {
    /// The base frequency along the x-axis.
    float base_frequency_x = 0.0f;
    /// The base frequency along the y-axis.
    float base_frequency_y = 0.0f;
    /// The number of octaves.
    int32_t num_octaves = 1;
    /// The random seed, truncated towards zero.
    float seed = 0.0f;
    /// Whether the noise tiles seamlessly across the subregion.
    bool stitch_tiles = false;
    /// The noise function.
    TurbulenceType kind = TurbulenceType::Turbulence;

    bool operator==(const Turbulence&) const = default;
};

// --- primitive/mod.rs -------------------------------------------------------

/// A filter primitive. `Image` holds the content of `feImage` nodes.
template<typename I>
struct Primitive {
    std::variant<Blend, ColorMatrix, ComponentTransfer, Composite, ConvolveMatrix,
                 DiffuseLighting, DisplacementMap, DropShadow, Flood, GaussianBlur,
                 I, Merge, Morphology, Offset, SpecularLighting, Tile, Turbulence> v;

    bool operator==(const Primitive&) const = default;

    /// The primitive with the content of an `feImage` mapped by `f`.
    /// Port of try_map_image: returns true on success. On failure (f returned
    /// false) `out` is untouched and the result is false.
    template<typename F>
    bool try_map_image(F&& f, Primitive& out) && {
        if (auto* img = std::get_if<I>(&v)) {
            I mapped;
            if (!f(std::move(*img), mapped)) return false;
            out.v = std::move(mapped);
            return true;
        }
        out.v = std::move(v);
        return true;
    }
};

} // namespace filtra_types
