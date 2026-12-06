// Port of filtra/src/plan/mod.rs
//
// C++ deviation: the `Step` enum with payloads becomes a `std::variant` of tag
// structs, and `reads()` returns a `std::vector` instead of an iterator.

/*
Rust source (filtra/src/plan/mod.rs):
------------------------------------
//! Turns a filter into steps on pixel images, which settle everything that affects the result.
//!
//! Every step writes all pixels of its destination image. Pixels outside of a source image are
//! transparent black.

mod buffers;
mod planner;

pub(crate) use buffers::assign_buffers;
pub(crate) use planner::plan;

/// The steps that evaluate a filter.
pub(crate) struct Plan {
    pub(crate) steps: Vec<Step>,
    pub(crate) rects: Vec<IntRect>,
    pub(crate) output: ImageId,
}

/// An operation that computes the result of a primitive.
pub(crate) enum Step {
    Alpha { src: ImageId, dst: ImageId },
    Convert { src: ImageId, dst: ImageId, from: ColorSpace, to: ColorSpace },
    Flood { dst: ImageId, color: [u8; 4] },
    Image { dst: ImageId, node: usize },
    Offset { src: ImageId, dst: ImageId, dx: i64, dy: i64 },
    Tile { src: ImageId, cell: IntRect, dst: ImageId },
    Composite { src: ImageId, backdrop: ImageId, operator: CompositeOperator, dst: ImageId },
    Blend { src: ImageId, backdrop: ImageId, mode: BlendMode, composite: bool, dst: ImageId },
    Merge { srcs: Vec<ImageId>, dst: ImageId },
    Morphology { src: ImageId, dst: ImageId, operator: MorphologyOperator, rx: u32, ry: u32 },
    DisplacementMap { src: ImageId, map: ImageId, dst: ImageId, scale: [f32; 2], channels: [ColorChannel; 2] },
    Turbulence { dst: ImageId, turbulence: Turbulence },
    ColorMatrix { src: ImageId, dst: ImageId, matrix: [f32; 20] },
    ComponentTransfer { src: ImageId, dst: ImageId, functions: [Vec<[f32; 2]>; 4] },
    ConvolveMatrix { src: ImageId, dst: ImageId, convolution: Convolution },
    Lighting { src: ImageId, dst: ImageId, lighting: Lighting },
    GaussianBlur { src: ImageId, dst: ImageId, std_dev: [f32; 2] },
}

/// An image that a step reads or writes.
pub(crate) struct ImageId(pub(crate) usize);
*/

#pragma once

#include "color_space.hpp"
#include "convolve_matrix.hpp"
#include "lighting.hpp"
#include "rect.hpp"
#include "turbulence.hpp"
#include "../../filtra_types/src/filter.hpp"

#include <array>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

namespace filtra::plan {

using filtra_core::ColorSpace;
using filtra_core::Convolution;
using filtra_core::IntRect;
using filtra_types::BlendMode;
using filtra_types::ColorChannel;
using filtra_types::CompositeOperator;
using filtra_types::MorphologyOperator;

/// An image that a step reads or writes.
struct ImageId {
    size_t value = 0;

    bool operator==(const ImageId&) const = default;
};

/// Copies the alpha channel of an image with black color.
struct Alpha {
    ImageId src;
    ImageId dst;
    bool operator==(const Alpha&) const = default;
};

/// Converts the colors of an image.
struct Convert {
    ImageId src;
    ImageId dst;
    ColorSpace from = ColorSpace::Srgb;
    ColorSpace to = ColorSpace::Srgb;
    bool operator==(const Convert&) const = default;
};

/// Fills with a premultiplied color.
struct Flood {
    ImageId dst;
    std::array<uint8_t, 4> color{};
    bool operator==(const Flood&) const = default;
};

/// Fills with the image of an `feImage` node, which the caller renders.
struct Image {
    ImageId dst;
    /// The index of the `feImage` node in the filter.
    size_t node = 0;
    bool operator==(const Image&) const = default;
};

/// Moves an image by whole pixels.
struct Offset {
    ImageId src;
    ImageId dst;
    int64_t dx = 0;
    int64_t dy = 0;
    bool operator==(const Offset&) const = default;
};

/// Repeats the `cell` part of an image.
struct Tile {
    ImageId src;
    /// The repeated pixels.
    IntRect cell{};
    ImageId dst;
    bool operator==(const Tile&) const = default;
};

/// Composites `src` onto `backdrop`.
struct Composite {
    ImageId src;
    ImageId backdrop;
    CompositeOperator operator_;
    ImageId dst;
    bool operator==(const Composite&) const = default;
};

/// Blends `src` into `backdrop`.
struct Blend {
    ImageId src;
    ImageId backdrop;
    BlendMode mode = BlendMode::Normal;
    /// Whether the result is composited onto the backdrop with source over.
    bool composite = false;
    ImageId dst;
    bool operator==(const Blend&) const = default;
};

/// Stacks images with source over, the first one at the bottom.
struct Merge {
    std::vector<ImageId> srcs;
    ImageId dst;
    bool operator==(const Merge&) const = default;
};

/// Sets each pixel to the component-wise minimum or maximum of an image over the
/// `2 rx + 1` by `2 ry + 1` pixels centered on it.
struct Morphology {
    ImageId src;
    ImageId dst;
    MorphologyOperator operator_ = MorphologyOperator::Erode;
    uint32_t rx = 0;
    uint32_t ry = 0;
    bool operator==(const Morphology&) const = default;
};

/// Moves the pixels of `src` by the channels of `map`.
struct DisplacementMap {
    ImageId src;
    ImageId map;
    ImageId dst;
    /// The horizontal and vertical displacement scale in pixels.
    std::array<float, 2> scale{};
    /// The channels of `map` moving pixels along x and y.
    std::array<ColorChannel, 2> channels{};
    bool operator==(const DisplacementMap&) const = default;
};

/// Fills with Perlin turbulence.
struct Turbulence {
    ImageId dst;
    filtra_core::Turbulence turbulence;
    bool operator==(const Turbulence&) const = default;
};

/// Transforms the unpremultiplied colors of an image with a matrix.
struct ColorMatrix {
    ImageId src;
    ImageId dst;
    /// A 4x5 matrix in row-major order, applied to `[R, G, B, A, 1]`.
    std::array<float, 20> matrix{};
    bool operator==(const ColorMatrix&) const = default;
};

/// Remaps the unpremultiplied channels of an image with a function per channel.
struct ComponentTransfer {
    ImageId src;
    ImageId dst;
    /// The functions of red, green, blue and alpha, as the values at the start and end of
    /// equal regions of `[0, 1]`.
    std::array<std::vector<std::array<float, 2>>, 4> functions;
    bool operator==(const ComponentTransfer&) const = default;
};

/// Sets each pixel to the sum of the pixels of `src` around it, weighted by a matrix.
struct ConvolveMatrix {
    ImageId src;
    ImageId dst;
    Convolution convolution;
    bool operator==(const ConvolveMatrix&) const = default;
};

/// Lights the alpha of `src` as a height map, sampled at the corner of each pixel with the
/// smallest user-space coordinates.
struct Lighting {
    ImageId src;
    ImageId dst;
    filtra_core::Lighting lighting;
    bool operator==(const Lighting&) const = default;
};

/// Blurs an image with a Gaussian.
struct GaussianBlur {
    ImageId src;
    ImageId dst;
    /// The standard deviations along x and y in pixels.
    std::array<float, 2> std_dev{};
    bool operator==(const GaussianBlur&) const = default;
};

/// An operation that computes the result of a primitive.
struct Step {
    using Payload = std::variant<Alpha, Convert, Flood, Image, Offset, Tile, Composite, Blend,
                                 Merge, Morphology, DisplacementMap, Turbulence, ColorMatrix,
                                 ComponentTransfer, ConvolveMatrix, Lighting, GaussianBlur>;

    Payload v;

    template<typename T>
    Step(T&& payload) : v(std::forward<T>(payload)) {}

    /// The images that the step reads.
    std::vector<ImageId> reads() const;

    /// The image that the step writes.
    ImageId writes() const;

    bool operator==(const Step&) const = default;
};

/// The steps that evaluate a filter.
struct Plan {
    /// The steps in execution order.
    std::vector<Step> steps;
    /// The pixels of each image, indexed by `ImageId`.
    std::vector<IntRect> rects;
    /// The result in sRGB.
    ImageId output;
};

} // namespace filtra::plan
