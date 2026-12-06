// Port of filtra_kernels/src/color_space.rs

#include "color_space.hpp"

#include <array>
#include <cmath>
#include <cstring>

namespace filtra_kernels {

namespace {

using ConversionTable = std::array<std::array<uint8_t, 256>, 256>;

float srgb_to_linear(float c) {
    return c <= 0.04045f ? c / 12.92f
                         : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float linear_to_srgb(float c) {
    return c <= 0.0031308f ? c * 12.92f
                           : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

/// One exact result for every combination of alpha (outer index) and premultiplied color value.
const ConversionTable& table(bool to_linear) {
    static const ConversionTable to_linear_table = [] {
        ConversionTable t{};

        for (size_t alpha = 1; alpha < 256; alpha += 1) {
            const float a = static_cast<float>(alpha);

            for (size_t color = 0; color < alpha; color += 1) {
                const float c = static_cast<float>(color) / a;
                const float converted = srgb_to_linear(c);

                t[alpha][color] = static_cast<uint8_t>(converted * a + 0.5f);
            }

            for (size_t color = alpha; color < 256; color += 1) {
                t[alpha][color] = static_cast<uint8_t>(alpha);
            }
        }

        return t;
    }();

    static const ConversionTable to_srgb_table = [] {
        ConversionTable t{};

        for (size_t alpha = 1; alpha < 256; alpha += 1) {
            const float a = static_cast<float>(alpha);

            for (size_t color = 0; color < alpha; color += 1) {
                const float c = static_cast<float>(color) / a;
                const float converted = linear_to_srgb(c);

                t[alpha][color] = static_cast<uint8_t>(converted * a + 0.5f);
            }

            for (size_t color = alpha; color < 256; color += 1) {
                t[alpha][color] = static_cast<uint8_t>(alpha);
            }
        }

        return t;
    }();

    return to_linear ? to_linear_table : to_srgb_table;
}

} // namespace

void convert(const Source& src, const Target& dst, filtra_core::ColorSpace from,
             filtra_core::ColorSpace to) {
    const bool convert_colors = from != to;
    const ConversionTable* lookup = convert_colors ? &table(to == filtra_core::ColorSpace::LinearRgb)
                                                   : nullptr;

    const std::array<IntRect, 1> rects{src.rect()};
    for_each_segment(dst, rects, [&](int32_t y, int32_t x0, int32_t x1,
                                     std::span<uint8_t> output) {
        const auto source = src.row(y, x0, x1);

        if (!source.has_value()) {
            std::fill(output.begin(), output.end(), uint8_t{0});
            return;
        }

        if (lookup == nullptr) {
            std::memcpy(output.data(), source->data(), output.size());
            return;
        }

        for (size_t i = 0; i < output.size() / 4; i += 1) {
            const uint8_t* pixel = source->data() + i * 4;
            const auto& results = (*lookup)[pixel[3]];

            output[i * 4 + 0] = results[pixel[0]];
            output[i * 4 + 1] = results[pixel[1]];
            output[i * 4 + 2] = results[pixel[2]];
            output[i * 4 + 3] = pixel[3];
        }
    });
}

} // namespace filtra_kernels
