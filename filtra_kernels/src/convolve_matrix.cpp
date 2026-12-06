// Port of filtra_kernels/src/convolve_matrix.rs

#include "convolve_matrix.hpp"

#include "simd.hpp"

#include <cassert>
#include <cstdint>
#include <optional>
#include <vector>

namespace filtra_kernels {
namespace {

using filtra_types::EdgeMode;

/// The result of wrapping `index` into `0..len`, or nothing for `EdgeMode::None`.
std::optional<size_t> extend(int64_t index, size_t len, EdgeMode edge_mode) {
    const int64_t len64 = static_cast<int64_t>(len);

    if (index >= 0 && index < len64) {
        return static_cast<size_t>(index);
    }

    switch (edge_mode) {
        case EdgeMode::Duplicate:
            return static_cast<size_t>(index < 0 ? 0 : len64 - 1);
        case EdgeMode::Wrap: {
            int64_t wrapped = index % len64;
            if (wrapped < 0) {
                wrapped += len64;
            }
            return static_cast<size_t>(wrapped);
        }
        case EdgeMode::Mirror: {
            int64_t reflected = index % (2 * len64);
            if (reflected < 0) {
                reflected += 2 * len64;
            }
            return static_cast<size_t>(reflected < len64 ? reflected : 2 * len64 - 1 - reflected);
        }
        case EdgeMode::None:
            return std::nullopt;
    }

    return std::nullopt;
}

/// The rows of the input that the weights cover, extended by the edge mode.
struct ExtendedRows {
    filtra_core::IntRect rect;
    size_t width = 0;
    size_t extended = 0;
    /// Leaves room for reading a full chunk past the last pixel.
    size_t stride = 0;
    size_t target_x = 0;
    EdgeMode edge_mode = EdgeMode::None;

    static ExtendedRows new_(filtra_core::IntRect rect, const filtra_core::Convolution& convolution) {
        const size_t width = static_cast<size_t>(rect.width());
        const size_t columns = static_cast<size_t>(convolution.size[0]);

        return ExtendedRows{rect, width, width + columns - 1, width + columns - 1 + 8,
                            static_cast<size_t>(convolution.target[0]), convolution.edge_mode};
    }

    void fill(const Source& src, std::optional<size_t> row, std::span<uint8_t> pixels,
              std::span<float> planes, bool preserve_alpha) const {
        std::fill(planes.begin(), planes.end(), 0.0f);

        if (!row.has_value()) {
            return;
        }

        const int64_t y = static_cast<int64_t>(rect.y0) + static_cast<int64_t>(*row);
        src.copy_row(y, static_cast<int64_t>(rect.x0), pixels.subspan(0, width * 4));

        fill_chunks(pixels, planes, preserve_alpha);
        fill_border(planes);
    }

private:
    void fill_chunks(std::span<uint8_t> pixels, std::span<float> planes, bool preserve_alpha) const {
        size_t k = 0;

        for (size_t offset = 0; offset + 32 <= pixels.size(); offset += 32) {
            const size_t start = target_x + 8 * k;
            const auto channels = unpack(pixels.data() + offset);
            std::array<f32x8, 4> values;

            if (preserve_alpha) {
                values = unpremultiply(channels);
            } else {
                constexpr float scale = 1.0f / 255.0f;
                values = {
                    channels[0] * f32x8::splat(scale),
                    channels[1] * f32x8::splat(scale),
                    channels[2] * f32x8::splat(scale),
                    channels[3] * f32x8::splat(scale),
                };
            }

            for (size_t channel = 0; channel < 4; channel += 1) {
                values[channel].store_slice(planes.data() + channel * stride + start);
            }

            k += 1;
        }
    }

    void fill_border(std::span<float> planes) const {
        const auto copy_column = [&](size_t column) {
            const int64_t x = static_cast<int64_t>(column) - static_cast<int64_t>(target_x);
            const auto source = extend(x, width, edge_mode);

            if (!source.has_value()) {
                return;
            }

            for (size_t channel = 0; channel < 4; channel += 1) {
                float* plane = planes.data() + channel * stride;
                plane[column] = plane[target_x + *source];
            }
        };

        for (size_t column = 0; column < target_x; column += 1) {
            copy_column(column);
        }

        for (size_t column = target_x + width; column < extended; column += 1) {
            copy_column(column);
        }
    }
};

} // namespace

void convolve_matrix(const Source& src, const Target& dst,
                     const filtra_core::Convolution& convolution) {
    const size_t columns = static_cast<size_t>(convolution.size[0]);
    const size_t rows = static_cast<size_t>(convolution.size[1]);

    assert(convolution.weights.size() == columns * rows &&
           "the number of weights doesn't match the size");
    assert(convolution.target[0] < convolution.size[0] &&
           convolution.target[1] < convolution.size[1] && "the target is outside the weights");
    (void)columns;
    (void)rows;

    const filtra_core::IntRect rect = dst.rect();

    if (rect.is_empty()) {
        return;
    }

    const size_t height = static_cast<size_t>(rect.height());
    const ExtendedRows input = ExtendedRows::new_(rect, convolution);
    const size_t slot_len = 4 * input.stride;
    std::vector<float> cache(rows * slot_len, 0.0f);
    std::vector<std::optional<size_t>> held(rows);
    const bool preserve_alpha = convolution.preserve_alpha;
    const size_t channels = preserve_alpha ? 3 : 4;
    const f32x8 bias = f32x8::splat(convolution.bias);
    std::vector<size_t> slots(rows, 0);
    // Rows are converted in whole chunks, so the pixels past the width stay transparent.
    std::vector<uint8_t> pixels((input.width + 7) / 8 * 8 * 4, 0);
    const size_t target_y = static_cast<size_t>(convolution.target[1]);

    Target target = dst;
    RowsMut rows_mut = target.rows_mut();
    size_t y = 0;

    while (std::optional<RowMut> row_mut = rows_mut.next()) {
        for (size_t i = 0; i < rows; i += 1) {
            const size_t row = y + i;
            const auto input_row = extend(static_cast<int64_t>(row) - static_cast<int64_t>(target_y),
                                          height, convolution.edge_mode);
            const size_t index = row % rows;

            if (held[index] != input_row) {
                input.fill(src, input_row, pixels,
                           std::span<float>(cache.data() + index * slot_len, slot_len),
                           preserve_alpha);
                held[index] = input_row;
            }

            slots[i] = index * slot_len;
        }

        const size_t center = slots[target_y] + 3 * input.stride + input.target_x;
        const size_t stride = input.stride;

        for_each_output_chunk(row_mut->bytes, [&](size_t i, uint8_t* output) {
            const size_t x = 8 * i;
            std::array<f32x8, 4> sums{};

            for (size_t r = 0; r < rows; r += 1) {
                const size_t slot = slots[r];

                for (size_t j = 0; j < columns; j += 1) {
                    const float weight = convolution.weights[r * columns + j];

                    if (weight == 0.0f) {
                        continue;
                    }

                    const f32x8 value = f32x8::splat(weight);

                    for (size_t channel = 0; channel < channels; channel += 1) {
                        const float* window = cache.data() + slot + channel * stride + x;
                        sums[channel] =
                            mul_add(f32x8::from_slice(window + j), value, sums[channel]);
                    }
                }
            }

            const auto [r, g, b, a] = sums;
            std::array<f32x8, 4> packed;

            if (preserve_alpha) {
                const f32x8 alpha = f32x8::from_slice(cache.data() + center + x);
                const f32x8 biased = bias * alpha;
                packed = premultiply({r + biased, g + biased, b + biased, alpha});
            } else {
                const f32x8 alpha = min(max(a + bias, f32x8::splat(0.0f)), f32x8::splat(1.0f));
                const f32x8 biased = bias * alpha;
                const auto color = [&](const f32x8& sum) {
                    return min(max(sum + biased, f32x8::splat(0.0f)), alpha) * f32x8::splat(255.0f);
                };
                packed = {color(r), color(g), color(b), alpha * f32x8::splat(255.0f)};
            }

            pack(packed, output);
        });

        y += 1;
    }
}

} // namespace filtra_kernels
