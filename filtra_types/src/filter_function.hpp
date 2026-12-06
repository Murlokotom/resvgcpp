// Port of filtra_types/src/filter_function.rs

#pragma once

#include "color.hpp"
#include "filter.hpp"
#include "primitive/mod.hpp"
#include <algorithm>
#include <vector>

namespace filtra_types {

/// A CSS filter function, with percentages converted so that 100% is 1.
struct FilterFunction {
    struct Blur { float std_dev = 0.0f; };
    struct Brightness { float amount = 1.0f; };
    struct Contrast { float amount = 1.0f; };
    struct DropShadow {
        /// The shadow offset along the x-axis.
        float dx = 0.0f;
        /// The shadow offset along the y-axis.
        float dy = 0.0f;
        /// The standard deviation of the shadow blur.
        float std_dev = 0.0f;
        /// The shadow color.
        Color color = Color::black();
    };
    struct Grayscale { float amount = 1.0f; };
    struct HueRotate { float angle = 0.0f; };
    struct Invert { float amount = 1.0f; };
    struct Opacity { float amount = 1.0f; };
    struct Saturate { float amount = 1.0f; };
    struct Sepia { float amount = 1.0f; };

    std::variant<Blur, Brightness, Contrast, DropShadow, Grayscale, HueRotate,
                 Invert, Opacity, Saturate, Sepia>
        v = Blur{};

    bool operator==(const FilterFunction&) const = default;

    /// The primitive equivalent to this function. Port of `to_primitive`.
    /// The edge mode computes to `none` for the `filter` property (§13.1.9).
    /// `I` is the content type of `feImage` nodes (`float` for the `filter`
    /// property, `Group` for `filter` elements).
    template<typename I>
    Primitive<I> to_primitive() const {
        if (auto* p = std::get_if<Blur>(&v)) {
            return Primitive<I>{GaussianBlur{p->std_dev, p->std_dev, EdgeMode::None}};
        }
        if (auto* p = std::get_if<Brightness>(&v)) {
            return rgb_transfer<I>(TransferFunction{TransferFunction::Linear{p->amount, 0.0f}});
        }
        if (auto* p = std::get_if<Contrast>(&v)) {
            return rgb_transfer<I>(TransferFunction{
                TransferFunction::Linear{p->amount, -(0.5f * p->amount) + 0.5f}});
        }
        if (auto* p = std::get_if<DropShadow>(&v)) {
            return Primitive<I>{filtra_types::DropShadow{p->dx, p->dy, p->std_dev, p->std_dev,
                                                         p->color, 1.0f}};
        }
        if (auto* p = std::get_if<Grayscale>(&v)) {
            float a = 1.0f - std::min(p->amount, 1.0f);
            ColorMatrix cm;
            cm.v = ColorMatrix::Matrix{{
                0.2126f + 0.7874f * a, 0.7152f - 0.7152f * a, 0.0722f - 0.0722f * a, 0.0f, 0.0f,
                0.2126f - 0.2126f * a, 0.7152f + 0.2848f * a, 0.0722f - 0.0722f * a, 0.0f, 0.0f,
                0.2126f - 0.2126f * a, 0.7152f - 0.7152f * a, 0.0722f + 0.9278f * a, 0.0f, 0.0f,
                0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
            }};
            return Primitive<I>{std::move(cm)};
        }
        if (auto* p = std::get_if<HueRotate>(&v)) {
            ColorMatrix cm;
            cm.v = ColorMatrix::HueRotate{p->angle};
            return Primitive<I>{std::move(cm)};
        }
        if (auto* p = std::get_if<Invert>(&v)) {
            float amount = std::min(p->amount, 1.0f);
            TransferFunction tf;
            tf.v = TransferFunction::Table{{amount, 1.0f - amount}};
            return rgb_transfer<I>(std::move(tf));
        }
        if (auto* p = std::get_if<Opacity>(&v)) {
            ComponentTransfer ct;
            TransferFunction tf;
            tf.v = TransferFunction::Table{{0.0f, std::min(p->amount, 1.0f)}};
            ct.alpha = std::move(tf);
            return Primitive<I>{std::move(ct)};
        }
        if (auto* p = std::get_if<Saturate>(&v)) {
            ColorMatrix cm;
            cm.v = ColorMatrix::Saturate{p->amount};
            return Primitive<I>{std::move(cm)};
        }
        // Sepia
        float a = 1.0f - std::min(std::get<Sepia>(v).amount, 1.0f);
        ColorMatrix cm;
        cm.v = ColorMatrix::Matrix{{
            0.393f + 0.607f * a, 0.769f - 0.769f * a, 0.189f - 0.189f * a, 0.0f, 0.0f,
            0.349f - 0.349f * a, 0.686f + 0.314f * a, 0.168f - 0.168f * a, 0.0f, 0.0f,
            0.272f - 0.272f * a, 0.534f - 0.534f * a, 0.131f + 0.869f * a, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
        }};
        return Primitive<I>{std::move(cm)};
    }

    /// `region` grown by what the function draws beyond it. Port of `extend`.
    Rect extend(Rect region) const {
        if (auto* p = std::get_if<Blur>(&v)) {
            // A blur visibly extends the content by about 3 standard deviations on each side.
            return region.outset(3.0f * std::max(p->std_dev, 0.0f));
        }
        if (auto* p = std::get_if<DropShadow>(&v)) {
            Rect shadow = region.outset(3.0f * std::max(p->std_dev, 0.0f));
            shadow.x += p->dx;
            shadow.y += p->dy;
            return region.union_(shadow);
        }
        return region;
    }

private:
    template<typename I>
    static Primitive<I> rgb_transfer(TransferFunction function) {
        ComponentTransfer ct;
        TransferFunction f1 = function;
        TransferFunction f2 = function;
        ct.red = std::move(f1);
        ct.green = std::move(f2);
        ct.blue = std::move(function);
        ct.alpha = TransferFunction{}; // Identity
        return Primitive<I>{std::move(ct)};
    }
};

/// The filter equivalent to a list of filter functions applied to content
/// within `bounds`. Port of Filter::from_functions.
template<typename I>
Filter<I> filter_from_functions(const std::vector<FilterFunction>& functions, Rect bounds) {
    Filter<I> filter(bounds);
    Input input = Input::source_graphic();
    for (const FilterFunction& function : functions) {
        filter.region = function.extend(filter.region);
        Node<I> node = Node<I>::new_(function.template to_primitive<I>(), {input});
        node.color_interpolation = ColorInterpolation::Srgb;
        input = filter.push(std::move(node));
    }
    return filter;
}

} // namespace filtra_types
