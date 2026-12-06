// Port of filtra/src/plan/planner.rs
// C++ deviation: `Planner<I>` is a class template over the `feImage` content type, so the
// Rust free function `plan` is an inline template here. `color_interpolation` is compared
// against `Auto` in Rust, which C++ models as the same `LinearRgb`-defaulting branch.

#pragma once

#include "../transform.hpp"
#include "mod.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace filtra::plan {

namespace detail {

/// `v as i32`: truncates, saturates, and maps NaN to zero.
inline int32_t as_i32(float v) {
    if (v != v) return 0;

    const double d = static_cast<double>(v);

    if (d <= static_cast<double>(std::numeric_limits<int32_t>::min())) {
        return std::numeric_limits<int32_t>::min();
    }
    if (d >= static_cast<double>(std::numeric_limits<int32_t>::max())) {
        return std::numeric_limits<int32_t>::max();
    }

    return static_cast<int32_t>(d);
}

/// `v as u32`: truncates, saturates, and maps NaN to zero.
inline uint32_t as_u32(float v) {
    if (v != v) return 0;

    const double d = static_cast<double>(v);

    if (d <= 0.0) return 0;
    if (d >= static_cast<double>(std::numeric_limits<uint32_t>::max())) {
        return std::numeric_limits<uint32_t>::max();
    }

    return static_cast<uint32_t>(d);
}

/// `v as i64`: truncates, saturates, and maps NaN to zero.
inline int64_t as_i64(float v) {
    if (v != v) return 0;

    const double d = static_cast<double>(v);

    if (d <= -9223372036854775808.0) return std::numeric_limits<int64_t>::min();
    if (d >= 9223372036854775807.0) return std::numeric_limits<int64_t>::max();

    return static_cast<int64_t>(d);
}

/// `x.round()` followed by `as i64`.
inline int64_t round_as_i64(float x) { return as_i64(std::round(x)); }

/// `f32::to_radians`.
inline float to_radians(float degrees) { return degrees * 0.017453292519943295769f; }

/// `color_in`: the color in the given space, clamped to `[0, 1]`.
inline std::array<float, 3> color_in(const filtra_types::Color& color, ColorSpace space) {
    std::array<float, 3> out{};

    const std::array<float, 3> rgb = {color.r, color.g, color.b};
    for (size_t i = 0; i < 3; i += 1) {
        const float c = std::clamp(rgb[i], 0.0f, 1.0f);

        out[i] = space == ColorSpace::Srgb
                     ? c
                     : (c <= 0.04045f ? c / 12.92f
                                      : std::pow((c + 0.055f) / 1.055f, 2.4f));
    }

    return out;
}

/// `premultiplied_rgba8`: rounds `[0, 255]` by adding 0.5 and truncating.
inline std::array<uint8_t, 4> premultiplied_rgba8(const filtra_types::Color& color) {
    const float alpha = std::clamp(color.a, 0.0f, 1.0f);
    const auto to_u8 = [](float value) { return static_cast<uint8_t>(value * 255.0f + 0.5f); };

    return {to_u8(std::clamp(color.r, 0.0f, 1.0f) * alpha),
            to_u8(std::clamp(color.g, 0.0f, 1.0f) * alpha),
            to_u8(std::clamp(color.b, 0.0f, 1.0f) * alpha), to_u8(alpha)};
}

/// `matrix`: every `feColorMatrix` type as its matrix.
inline std::array<float, 20> matrix(const filtra_types::ColorMatrix& color_matrix) {
    if (const auto* m = std::get_if<filtra_types::ColorMatrix::Matrix>(&color_matrix.v)) {
        return m->values;
    }

    if (const auto* saturate = std::get_if<filtra_types::ColorMatrix::Saturate>(&color_matrix.v)) {
        const float s = saturate->value;

        return {
            0.213f + 0.787f * s, 0.715f - 0.715f * s, 0.072f - 0.072f * s, 0.0f, 0.0f,
            0.213f - 0.213f * s, 0.715f + 0.285f * s, 0.072f - 0.072f * s, 0.0f, 0.0f,
            0.213f - 0.213f * s, 0.715f - 0.715f * s, 0.072f + 0.928f * s, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
        };
    }

    if (const auto* rotate =
            std::get_if<filtra_types::ColorMatrix::HueRotate>(&color_matrix.v)) {
        const float radians = to_radians(rotate->angle);
        const float sin = std::sin(radians);
        const float cos = std::cos(radians);
        const auto a = [cos, sin](float constant, float cos_factor, float sin_factor) {
            return constant + cos * cos_factor + sin * sin_factor;
        };

        return {
            a(0.213f, 0.787f, -0.213f), a(0.715f, -0.715f, -0.715f), a(0.072f, -0.072f, 0.928f),
            0.0f, 0.0f, a(0.213f, -0.213f, 0.143f), a(0.715f, 0.285f, 0.140f),
            a(0.072f, -0.072f, -0.283f), 0.0f, 0.0f, a(0.213f, -0.213f, -0.787f),
            a(0.715f, -0.715f, 0.715f), a(0.072f, 0.928f, 0.072f), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
            1.0f, 0.0f,
        };
    }

    return {
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.2126f, 0.7152f, 0.0722f, 0.0f, 0.0f,
    };
}

/// `std_dev`: negative values disable the blur like zero does (SS9.14).
inline std::array<float, 2> std_dev(const std::array<float, 2>& values, const Transform& transform) {
    const auto clamp_zero = [](float v) { return v > 0.0f ? v : 0.0f; };

    return {clamp_zero(values[0]) * std::fabs(transform.sx),
            clamp_zero(values[1]) * std::fabs(transform.sy)};
}

/// `offset_source`: the source rect of a drop shadow, before it is shifted.
inline IntRect offset_source(const IntRect& rect, int64_t dx, int64_t dy) {
    const auto back = [](int32_t edge, int64_t delta) {
        const int64_t v = static_cast<int64_t>(edge) - delta;

        if (v < static_cast<int64_t>(std::numeric_limits<int32_t>::min())) {
            return std::numeric_limits<int32_t>::min();
        }
        if (v > static_cast<int64_t>(std::numeric_limits<int32_t>::max())) {
            return std::numeric_limits<int32_t>::max();
        }

        return static_cast<int32_t>(v);
    };

    return IntRect::new_(back(rect.x0, dx), back(rect.y0, dy), back(rect.x1, dx),
                         back(rect.y1, dy));
}

/// `light`: the primitive's light source as `filtra_core::Light`.
inline filtra_core::Light light(const filtra_types::LightSource& source) {
    if (const auto* distant = std::get_if<filtra_types::DistantLight>(&source)) {
        const float azimuth = to_radians(distant->azimuth);
        const float elevation = to_radians(distant->elevation);

        return filtra_core::Light{filtra_core::Light::Distant{
            {std::cos(azimuth) * std::cos(elevation), std::sin(azimuth) * std::cos(elevation),
             std::sin(elevation)}}};
    }

    if (const auto* point = std::get_if<filtra_types::PointLight>(&source)) {
        return filtra_core::Light{
            filtra_core::Light::Point{{point->x, point->y, point->z}}};
    }

    const auto& spot = std::get<filtra_types::SpotLight>(source);

    const std::array<float, 3> axis = {spot.points_at_x - spot.x, spot.points_at_y - spot.y,
                                       spot.points_at_z - spot.z};
    const float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);

    std::array<float, 3> direction = {0.0f, 0.0f, 0.0f};
    if (length != 0.0f) {
        // A light pointing at itself has no direction and lights nothing.
        direction = {axis[0] / length, axis[1] / length, axis[2] / length};
    }

    return filtra_core::Light{filtra_core::Light::Spot{
        {spot.x, spot.y, spot.z},
        direction,
        spot.specular_exponent,
        spot.limiting_cone_angle.has_value()
            ? std::optional<float>(std::cos(to_radians(*spot.limiting_cone_angle)))
            : std::nullopt}};
}

/// `convolve_matrix`: the convolution of a `feConvolveMatrix`, or nothing when its kernel
/// has the wrong number of entries (SS9.9), which makes the primitive a pass-through.
inline std::optional<Convolution> convolve_matrix(const filtra_types::ConvolveMatrix& convolution,
                                                  const Transform& transform) {
    // An unsupported value invalidates its attribute ("Partial implementations"), which then
    // takes its initial value.
    std::array<uint32_t, 2> size = {convolution.order_x, convolution.order_y};
    if (size[0] == 0 || size[1] == 0) size = {3, 3};

    const std::array<bool, 2> flipped = {transform.sx < 0.0f, transform.sy < 0.0f};

    std::array<uint32_t, 2> target{};
    for (size_t i = 0; i < 2; i += 1) {
        const std::optional<int32_t> specified =
            i == 0 ? convolution.target_x : convolution.target_y;
        const uint32_t len = size[i];

        uint32_t value = len / 2;
        if (specified.has_value() && *specified >= 0) {
            const uint32_t candidate = static_cast<uint32_t>(*specified);

            if (candidate < len) value = candidate;
        }

        target[i] = flipped[i] ? len - 1 - value : value;
    }

    // A kernel matrix with the wrong number of entries makes the primitive a pass-through (SS9.9).
    const uint64_t len = static_cast<uint64_t>(size[0]) * static_cast<uint64_t>(size[1]);

    if (convolution.kernel.size() != len) return std::nullopt;

    // `f64` keeps the sum of large weights finite.
    double sum = 0.0;
    for (const float weight : convolution.kernel) sum += static_cast<double>(weight);

    double divisor;
    if (convolution.divisor.has_value() && *convolution.divisor != 0.0f &&
        std::isfinite(*convolution.divisor)) {
        divisor = static_cast<double>(*convolution.divisor);
    } else if (sum == 0.0) {
        divisor = 1.0;
    } else {
        divisor = sum;
    }

    // The kernel is rotated by 180 degrees relative to the pixels it covers (SS9.9), which a flip
    // of the pixels undoes along its axis.
    const auto index = [](size_t i, size_t len_, bool flipped_) {
        return flipped_ ? i : len_ - 1 - i;
    };

    const size_t width = size[0];
    const size_t height = size[1];
    std::vector<float> weights;
    weights.reserve(width * height);

    for (size_t row = 0; row < height; row += 1) {
        const size_t row_index = index(row, height, flipped[1]);

        for (size_t column = 0; column < width; column += 1) {
            const size_t column_index = index(column, width, flipped[0]);

            weights.push_back(static_cast<float>(
                static_cast<double>(convolution.kernel[row_index * width + column_index]) /
                divisor));
        }
    }

    return Convolution{size,
                       std::move(weights),
                       target,
                       convolution.bias,
                       convolution.edge_mode,
                       convolution.preserve_alpha};
}

/// `regions`: a transfer function as the start and end of equal regions of `[0, 1]`.
inline std::vector<std::array<float, 2>> regions(const filtra_types::TransferFunction& function) {
    using TF = filtra_types::TransferFunction;

    if (const auto* table = std::get_if<TF::Table>(&function.v)) {
        const std::vector<float>& values = table->values;

        if (values.empty()) return {{0.0f, 1.0f}};
        if (values.size() == 1) return {{values[0], values[0]}};

        std::vector<std::array<float, 2>> out;
        out.reserve(values.size() - 1);

        for (size_t i = 1; i < values.size(); i += 1) {
            out.push_back({values[i - 1], values[i]});
        }

        return out;
    }

    if (const auto* discrete = std::get_if<TF::Discrete>(&function.v)) {
        if (discrete->values.empty()) return {{0.0f, 1.0f}};

        std::vector<std::array<float, 2>> out;
        out.reserve(discrete->values.size());

        for (const float value : discrete->values) out.push_back({value, value});

        return out;
    }

    if (const auto* linear = std::get_if<TF::Linear>(&function.v)) {
        return {{linear->intercept, linear->slope + linear->intercept}};
    }

    if (const auto* gamma = std::get_if<TF::Gamma>(&function.v)) {
        const auto at = [gamma](uint8_t i) {
            return gamma->amplitude * std::pow(static_cast<float>(i) / 255.0f, gamma->exponent) +
                   gamma->offset;
        };

        std::vector<std::array<float, 2>> out;
        out.reserve(255);

        for (uint32_t i = 0; i < 255; i += 1) {
            out.push_back({at(static_cast<uint8_t>(i)), at(static_cast<uint8_t>(i + 1))});
        }

        return out;
    }

    return {{0.0f, 1.0f}};
}

} // namespace detail

template<typename I>
class Planner {
public:
    struct Output {
        /// The result in `space`.
        ImageId image;
        ColorSpace space = ColorSpace::Srgb;
        /// The result in the other color space, if a step needs it.
        std::optional<ImageId> converted;
        /// The subregion, not clipped to the filter region.
        IntRect subregion{};
    };

    using Primitive = std::variant<
        filtra_types::Blend, filtra_types::ColorMatrix, filtra_types::ComponentTransfer,
        filtra_types::Composite, filtra_types::ConvolveMatrix, filtra_types::DiffuseLighting,
        filtra_types::DisplacementMap, filtra_types::DropShadow, filtra_types::Flood,
        filtra_types::GaussianBlur, I, filtra_types::Merge, filtra_types::Morphology,
        filtra_types::Offset, filtra_types::SpecularLighting, filtra_types::Tile,
        filtra_types::Turbulence>;

    Planner(const filtra_types::Filter<I>& filter, const Transform& transform, const IntRect& bounds)
        : nodes_(filter.nodes()),
          transform_(transform),
          region_(transform.covered_pixels(filter.region).intersect(bounds)),
          subregions_(filter.subregions()),
          outputs_(filter.nodes().size() + 2),
          steps_(),
          rects_() {}

    ImageId plan_output() {
        if (nodes_.empty()) {
            // A filter without primitives makes the element transparent.
            const ImageId dst = image(IntRect{});
            steps_.push_back(Flood{dst, {0, 0, 0, 0}});

            return dst;
        }

        const size_t last = nodes_.size() - 1;
        std::vector<bool> needed(nodes_.size(), false);
        needed[last] = true;

        for (size_t i = nodes_.size(); i > 0; i -= 1) {
            const size_t index = i - 1;

            if (!needed[index]) continue;

            for (const filtra_types::Input& input : nodes_[index].inputs) {
                if (input.kind == filtra_types::Input::Kind::Result) {
                    needed[input.index] = true;
                }
            }
        }

        for (size_t index = 0; index < nodes_.size(); index += 1) {
            if (needed[index]) plan_node(index);
        }

        return convert(last, ColorSpace::Srgb);
    }

    Plan into_plan(const ImageId& output) && {
        return Plan{std::move(steps_), std::move(rects_), output};
    }

private:
    const std::vector<filtra_types::Node<I>>& nodes_;
    Transform transform_;
    /// The filter region, clipped to the source.
    IntRect region_;
    std::vector<filtra_types::Rect> subregions_;
    /// The outputs of the nodes, followed by `SourceGraphic` and `SourceAlpha`.
    std::vector<std::optional<Output>> outputs_;
    std::vector<Step> steps_;
    std::vector<IntRect> rects_;

    std::array<int64_t, 2> offset(float dx, float dy) const {
        return {detail::round_as_i64(dx * transform_.sx),
                detail::round_as_i64(dy * transform_.sy)};
    }

    ImageId image(const IntRect& rect) {
        rects_.push_back(rect);

        return ImageId{rects_.size() - 1};
    }

    size_t plan_input(const filtra_types::Input& input) {
        size_t slot = 0;

        switch (input.kind) {
            case filtra_types::Input::Kind::Result:
                return input.index;
            case filtra_types::Input::Kind::SourceGraphic:
                slot = nodes_.size();
                break;
            case filtra_types::Input::Kind::SourceAlpha:
                slot = nodes_.size() + 1;
                break;
        }

        if (!outputs_[slot].has_value()) {
            const ImageId dst = image(region_);

            if (input.kind == filtra_types::Input::Kind::SourceAlpha) {
                const size_t source = plan_input(filtra_types::Input::source_graphic());
                const ImageId src = outputs_[source]->image;
                steps_.push_back(Alpha{src, dst});
            }

            outputs_[slot] = Output{dst, ColorSpace::Srgb, std::nullopt, region_};
        }

        return slot;
    }

    ImageId convert(size_t slot, ColorSpace space) {
        const Output output = *outputs_[slot];

        if (output.space == space) return output.image;
        if (output.converted.has_value()) return *output.converted;

        const ImageId dst = image(rects_[output.image.value]);
        steps_.push_back(Convert{output.image, dst, output.space, space});
        outputs_[slot]->converted = dst;

        return dst;
    }

    void plan_node(size_t index) {
        const filtra_types::Node<I>& node = nodes_[index];
        const IntRect subregion = transform_.covered_pixels(subregions_[index]);

        std::vector<size_t> slots;
        slots.reserve(node.inputs.size());
        for (const filtra_types::Input& input : node.inputs) slots.push_back(plan_input(input));

        const std::optional<Output> first = slots.empty() ? std::nullopt : outputs_[slots[0]];

        const ColorSpace interpolation =
            node.color_interpolation == filtra_types::ColorInterpolation::LinearRgb
                ? ColorSpace::LinearRgb
                : ColorSpace::Srgb;

        const Primitive& primitive = node.primitive.v;

        // `feOffset`, `feTile` and `feDisplacementMap` move pixels without changing them, so their
        // result stays in the color space of their input (SS10). Only the displacement map is read
        // in the primitive's color space (SS9.11).
        ColorSpace space;
        if (std::holds_alternative<I>(primitive) ||
            std::holds_alternative<filtra_types::Flood>(primitive)) {
            space = ColorSpace::Srgb;
        } else if (std::holds_alternative<filtra_types::Offset>(primitive) ||
                   std::holds_alternative<filtra_types::Tile>(primitive) ||
                   std::holds_alternative<filtra_types::DisplacementMap>(primitive)) {
            space = first.has_value() ? first->space : interpolation;
        } else {
            space = interpolation;
        }

        const std::optional<size_t> map =
            std::holds_alternative<filtra_types::DisplacementMap>(primitive)
                ? std::optional<size_t>(1)
                : std::nullopt;

        // Lighting only reads alpha (SS9.10, SS9.19), which no color space changes.
        const bool alpha_only = std::holds_alternative<filtra_types::DiffuseLighting>(primitive) ||
                                std::holds_alternative<filtra_types::SpecularLighting>(primitive);

        std::vector<ImageId> inputs;
        inputs.reserve(slots.size());
        for (size_t i = 0; i < slots.size(); i += 1) {
            const size_t slot = slots[i];

            if (alpha_only) {
                inputs.push_back(outputs_[slot]->image);
            } else {
                inputs.push_back(convert(slot, map.has_value() && *map == i ? interpolation : space));
            }
        }

        const ImageId dst = image(subregion.intersect(region_));

        steps_.push_back(make_step(index, primitive, inputs, first, dst, subregion, space));
        outputs_[index] = Output{dst, space, std::nullopt, subregion};
    }

    Step make_step(size_t index, const Primitive& primitive, const std::vector<ImageId>& inputs,
                   const std::optional<Output>& first, const ImageId& dst, const IntRect& subregion,
                   ColorSpace space) {
        const size_t count = inputs.size();

        if (const auto* flood = std::get_if<filtra_types::Flood>(&primitive)) {
            if (count == 0) {
                return Flood{dst, detail::premultiplied_rgba8(flood->color.with_opacity(flood->opacity))};
            }
        } else if (std::holds_alternative<I>(primitive)) {
            if (count == 0) return Image{dst, index};
        } else if (const auto* o = std::get_if<filtra_types::Offset>(&primitive)) {
            if (count == 1) {
                const std::array<int64_t, 2> delta = offset(o->dx, o->dy);
                return Offset{inputs[0], dst, delta[0], delta[1]};
            }
        } else if (std::holds_alternative<filtra_types::Tile>(primitive)) {
            if (count == 1) return Tile{inputs[0], first->subregion, dst};
        } else if (std::holds_alternative<filtra_types::Merge>(primitive)) {
            return Merge{inputs, dst};
        } else if (const auto* composite = std::get_if<filtra_types::Composite>(&primitive)) {
            if (count == 2) return Composite{inputs[0], inputs[1], composite->op, dst};
        } else if (const auto* blend = std::get_if<filtra_types::Blend>(&primitive)) {
            if (count == 2) {
                return Blend{inputs[0], inputs[1], blend->mode, !blend->no_composite, dst};
            }
        } else if (const auto* morphology = std::get_if<filtra_types::Morphology>(&primitive)) {
            if (count == 1) {
                // A radius that isn't positive disables the primitive, which passes its input on
                // (SS9.17). This includes a zero in only one of the two radii, which browsers
                // instead treat as a window of one pixel along that axis.
                if (!(morphology->radius_x > 0.0f && morphology->radius_y > 0.0f)) {
                    return Offset{inputs[0], dst, 0, 0};
                }

                return Morphology{inputs[0], dst, morphology->op,
                                  detail::as_u32(std::round(morphology->radius_x * std::fabs(transform_.sx))),
                                  detail::as_u32(std::round(morphology->radius_y * std::fabs(transform_.sy)))};
            }
        } else if (const auto* turbulence = std::get_if<filtra_types::Turbulence>(&primitive)) {
            if (count == 0) return turbulence_step(*turbulence, dst, subregion);
        } else if (const auto* displacement =
                       std::get_if<filtra_types::DisplacementMap>(&primitive)) {
            if (count == 2) {
                return DisplacementMap{
                    inputs[0], inputs[1], dst,
                    {displacement->scale * transform_.sx, displacement->scale * transform_.sy},
                    {displacement->x_channel, displacement->y_channel}};
            }
        } else if (const auto* color_matrix =
                       std::get_if<filtra_types::ColorMatrix>(&primitive)) {
            if (count == 1) return ColorMatrix{inputs[0], dst, detail::matrix(*color_matrix)};
        } else if (const auto* transfer =
                       std::get_if<filtra_types::ComponentTransfer>(&primitive)) {
            if (count == 1) {
                return ComponentTransfer{
                    inputs[0], dst,
                    {detail::regions(transfer->red), detail::regions(transfer->green),
                     detail::regions(transfer->blue), detail::regions(transfer->alpha)}};
            }
        } else if (const auto* blur = std::get_if<filtra_types::GaussianBlur>(&primitive)) {
            if (count == 1) {
                return GaussianBlur{inputs[0], dst,
                                    detail::std_dev({blur->std_dev_x, blur->std_dev_y}, transform_)};
            }
        } else if (const auto* diffuse = std::get_if<filtra_types::DiffuseLighting>(&primitive)) {
            if (count == 1) {
                return Lighting{inputs[0], dst,
                                {filtra_core::Reflection{filtra_core::Reflection::Diffuse{
                                     diffuse->diffuse_constant}},
                                 diffuse->surface_scale, detail::light(diffuse->light_source),
                                 detail::color_in(diffuse->lighting_color, space),
                                 {transform_.sx, transform_.sy},
                                 {transform_.tx, transform_.ty}}};
            }
        } else if (const auto* specular =
                       std::get_if<filtra_types::SpecularLighting>(&primitive)) {
            if (count == 1) {
                return Lighting{inputs[0], dst,
                                {filtra_core::Reflection{filtra_core::Reflection::Specular{
                                     specular->specular_constant, specular->specular_exponent}},
                                 specular->surface_scale, detail::light(specular->light_source),
                                 detail::color_in(specular->lighting_color, space),
                                 {transform_.sx, transform_.sy},
                                 {transform_.tx, transform_.ty}}};
            }
        } else if (const auto* convolution =
                       std::get_if<filtra_types::ConvolveMatrix>(&primitive)) {
            if (count == 1) {
                const std::optional<Convolution> planned =
                    detail::convolve_matrix(*convolution, transform_);

                if (planned.has_value()) return ConvolveMatrix{inputs[0], dst, *planned};

                return Offset{inputs[0], dst, 0, 0};
            }
        } else if (const auto* shadow = std::get_if<filtra_types::DropShadow>(&primitive)) {
            if (count == 1) return drop_shadow(*shadow, inputs[0], dst, space);
        }

        // A node with the wrong number of inputs for its primitive, or with a primitive whose
        // feature is disabled, is transparent.
        return Flood{dst, {0, 0, 0, 0}};
    }

    Step turbulence_step(const filtra_types::Turbulence& turbulence, const ImageId& dst,
                         const IntRect& subregion) {
        const std::array<float, 2> frequency = {turbulence.base_frequency_x,
                                                turbulence.base_frequency_y};

        const std::array<float, 2> base_frequency =
            frequency[0] >= 0.0f && frequency[1] >= 0.0f
                ? std::array<float, 2>{frequency[0] / transform_.sx,
                                       frequency[1] / transform_.sy}
                : std::array<float, 2>{0.0f, 0.0f};

        return plan::Turbulence{
            dst,
            filtra_core::Turbulence{
                base_frequency,
                turbulence.num_octaves >= 0 ? static_cast<uint32_t>(turbulence.num_octaves) : 1u,
                detail::as_i64(turbulence.seed),
                turbulence.stitch_tiles ? std::optional<IntRect>(subregion) : std::nullopt,
                turbulence.kind == filtra_types::TurbulenceType::FractalNoise,
                {transform_.tx, transform_.ty}}};
    }

    Step drop_shadow(const filtra_types::DropShadow& shadow, const ImageId& src, const ImageId& dst,
                     ColorSpace space) {
        const std::array<int64_t, 2> delta = offset(shadow.dx, shadow.dy);
        const IntRect source_rect =
            detail::offset_source(rects_[dst.value], delta[0], delta[1]).intersect(region_);
        const ImageId blurred = image(source_rect);
        const ImageId colored = image(source_rect);
        const ImageId shifted = image(rects_[dst.value]);
        const filtra_types::Color color = shadow.color.with_opacity(shadow.opacity);
        const std::array<float, 3> rgb = detail::color_in(color, space);

        const std::array<float, 20> shadow_matrix = {
            0.0f, 0.0f, 0.0f, 0.0f, rgb[0],
            0.0f, 0.0f, 0.0f, 0.0f, rgb[1],
            0.0f, 0.0f, 0.0f, 0.0f, rgb[2],
            0.0f, 0.0f, 0.0f, color.a,   0.0f,
        };

        steps_.push_back(GaussianBlur{
            src, blurred, detail::std_dev({shadow.std_dev_x, shadow.std_dev_y}, transform_)});
        steps_.push_back(ColorMatrix{blurred, colored, shadow_matrix});
        steps_.push_back(Offset{colored, shifted, delta[0], delta[1]});

        return Merge{{shifted, src}, dst};
    }
};

/// Plans `filter` for a source image covering `bounds`.
template<typename I>
Plan plan(const filtra_types::Filter<I>& filter, const Transform& transform, const IntRect& bounds) {
    Planner<I> planner(filter, transform, bounds);
    const ImageId output = planner.plan_output();

    return std::move(planner).into_plan(output);
}

} // namespace filtra::plan
