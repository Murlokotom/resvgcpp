// Port of filtra_kernels/src/lighting.rs

#include "lighting.hpp"

#include "simd.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace filtra_kernels {
namespace {

using filtra_core::IntRect;
using filtra_core::Light;
using filtra_core::Lighting;
using filtra_core::Reflection;

/// The horizontal and vertical slopes of the alpha, with the Sobel kernels of §9.10.
void gradient(std::optional<std::span<const float>> above,
              std::span<const float> center,
              std::optional<std::span<const float>> below, size_t width,
              std::span<float> slope_x, std::span<float> slope_y) {
    const auto weight = [](const std::optional<std::span<const float>>& row) {
        return row.has_value() ? 1.0f : 0.0f;
    };
    const float above_weight = weight(above);
    const float below_weight = weight(below);
    const float rows_scale = 1.0f / (above_weight + 2.0f + below_weight);
    // A difference over one row instead of two counts twice.
    const float span = above_weight + below_weight;
    const float difference_scale = span > 0.0f ? 2.0f / span : 0.0f;
    const std::span<const float> above_row = above.has_value() ? *above : center;
    const std::span<const float> below_row = below.has_value() ? *below : center;
    const auto column_difference = [&](size_t x) {
        return difference_scale * (below_row[x + 1] - above_row[x + 1]);
    };

    for (size_t x = 0; x < width; x += 8) {
        const auto load = [&](const std::span<const float>& row, size_t offset) {
            return f32x8::from_slice(row.data() + x + offset);
        };
        const auto horizontal = [&](const std::span<const float>& row) {
            return load(row, 2) - load(row, 0);
        };
        const auto vertical = [&](size_t offset) {
            return (load(below_row, offset) - load(above_row, offset)) * f32x8::splat(difference_scale);
        };

        const f32x8 x_sum = horizontal(above_row) * f32x8::splat(above_weight) +
                            horizontal(center) * f32x8::splat(2.0f) +
                            horizontal(below_row) * f32x8::splat(below_weight);
        (x_sum * f32x8::splat(rows_scale)).store_slice(slope_x.data() + x);

        const f32x8 y_sum = vertical(0) + vertical(1) * f32x8::splat(2.0f) + vertical(2);
        (y_sum * f32x8::splat(0.25f)).store_slice(slope_y.data() + x);
    }

    // The columns at the edges have a neighbor on one side only, which the vertical slopes weigh
    // by 2 and 1.
    if (width == 1) {
        slope_y[0] = column_difference(0);
    } else {
        slope_y[0] = (2.0f * column_difference(0) + column_difference(1)) / 3.0f;
        slope_y[width - 1] =
            (2.0f * column_difference(width - 1) + column_difference(width - 2)) / 3.0f;
    }
}

/// The unit vector towards a point light, and the inverse of the distance to it.
std::pair<std::array<f32x8, 3>, f32x8> towards(const std::array<float, 3>& position,
                                               const std::array<f32x8, 3>& point) {
    const std::array<f32x8, 3> delta{
        f32x8::splat(position[0]) - point[0],
        f32x8::splat(position[1]) - point[1],
        f32x8::splat(position[2]) - point[2],
    };
    const f32x8 distance = sqrt(mul_add(delta[0], delta[0],
                                        mul_add(delta[1], delta[1], delta[2] * delta[2])));
    const f32x8 inverse = f32x8::splat(1.0f) / distance;

    return {{delta[0] * inverse, delta[1] * inverse, delta[2] * inverse}, inverse};
}

void shade(const Lighting& lighting_, const IntRect& rect, size_t y, std::span<const float> alpha,
           std::span<const float> slope_x, std::span<const float> slope_y,
           std::span<uint8_t> output) {
    const float scale_x = lighting_.scale[0];
    const float scale_y = lighting_.scale[1];
    const float surface_scale = lighting_.surface_scale;
    // One pixel is `1 / scale` user units, which `dx` and `dy` of §9.10 are measured in.
    const float normal_x = -surface_scale * scale_x;
    const float normal_y = -surface_scale * scale_y;
    f32x8 lanes;
    for (size_t i = 0; i < 8; i += 1) {
        lanes.v[i] = static_cast<float>(i);
    }
    // Each pixel is lit at its corner with the smallest user-space coordinates, which is the
    // right or bottom one where the scale is negative.
    const float origin_x = lighting_.origin[0] - (lighting_.scale[0] < 0.0f ? 1.0f : 0.0f);
    const float origin_y = lighting_.origin[1] - (lighting_.scale[1] < 0.0f ? 1.0f : 0.0f);
    const float user_y =
        (static_cast<float>(rect.y0) + static_cast<float>(y) - origin_y) / scale_y;
    const float red = lighting_.color[0];
    const float green = lighting_.color[1];
    const float blue = lighting_.color[2];

    for_each_output_chunk(output, [&](size_t i, uint8_t* out) {
        const size_t x = 8 * i;
        const auto load = [&](std::span<const float> row, size_t offset) {
            return f32x8::from_slice(row.data() + x + offset);
        };
        const f32x8 nx = load(slope_x, 0) * f32x8::splat(normal_x);
        const f32x8 ny = load(slope_y, 0) * f32x8::splat(normal_y);
        const f32x8 length = f32x8::splat(1.0f) / sqrt(mul_add(nx, nx, mul_add(ny, ny, f32x8::splat(1.0f))));
        const std::array<f32x8, 3> normal{nx * length, ny * length, length};
        const f32x8 user_x =
            (lanes + f32x8::splat(static_cast<float>(rect.x0) + static_cast<float>(x) - origin_x)) /
            f32x8::splat(scale_x);
        const std::array<f32x8, 3> point{user_x, f32x8::splat(user_y),
                                         load(alpha, 1) * f32x8::splat(surface_scale)};

        std::array<f32x8, 3> to_light;
        f32x8 intensity;

        if (const auto* distant = std::get_if<Light::Distant>(&lighting_.light.v)) {
            to_light = {f32x8::splat(distant->direction[0]), f32x8::splat(distant->direction[1]),
                        f32x8::splat(distant->direction[2])};
            intensity = f32x8::splat(1.0f);
        } else if (const auto* point_light = std::get_if<Light::Point>(&lighting_.light.v)) {
            auto [to_light_value, unused] = towards(point_light->position, point);
            (void)unused;
            to_light = to_light_value;
            intensity = f32x8::splat(1.0f);
        } else {
            const auto& spot = std::get<Light::Spot>(lighting_.light.v);
            auto [to_light_value, inverse_distance] = towards(spot.position, point);
            to_light = to_light_value;
            const f32x8 sx = f32x8::splat(spot.direction[0]);
            const f32x8 sy = f32x8::splat(spot.direction[1]);
            const f32x8 sz = f32x8::splat(spot.direction[2]);
            // The cosine of the angle between the light's axis and the surface point.
            const f32x8 cosine = -(to_light[0] * sx + to_light[1] * sy + to_light[2] * sz);
            const f32x8 lit = select(gt(cosine, f32x8::splat(0.0f)), pow(cosine, spot.exponent),
                                     f32x8::splat(0.0f));

            if (spot.cone.has_value()) {
                // Anti-aliases the edge of the cone over one pixel, with the change of the cosine
                // across a pixel from its derivatives along x and y, which are
                // `(S + cosine × L) / distance`.
                const float limit = *spot.cone;
                const f32x8 dx = mul_add(cosine, to_light[0], sx) * inverse_distance *
                                 f32x8::splat(1.0f / scale_x);
                const f32x8 dy = mul_add(cosine, to_light[1], sy) * inverse_distance *
                                 f32x8::splat(1.0f / scale_y);
                const f32x8 change = sqrt(mul_add(dx, dx, dy * dy));
                const f32x8 coverage =
                    min(max((cosine - f32x8::splat(limit)) / change + f32x8::splat(0.5f),
                            f32x8::splat(0.0f)),
                        f32x8::splat(1.0f));
                intensity = lit * coverage;
            } else {
                intensity = lit;
            }
        }

        const auto [lx, ly, lz] = to_light;
        const auto [nnx, nny, nnz] = normal;
        std::array<f32x8, 4> pixels;

        if (const auto* diffuse = std::get_if<Reflection::Diffuse>(&lighting_.reflection.v)) {
            const f32x8 factor =
                mul_add(nnx, lx, mul_add(nny, ly, nnz * lz)) * intensity *
                f32x8::splat(diffuse->constant);
            const auto channel = [&](float color) {
                return min(max(factor * f32x8::splat(color), f32x8::splat(0.0f)),
                           f32x8::splat(1.0f)) *
                       f32x8::splat(255.0f);
            };
            pixels = {channel(red), channel(green), channel(blue), f32x8::splat(255.0f)};
        } else {
            const auto& specular = std::get<Reflection::Specular>(lighting_.reflection.v);
            // The halfway vector between the light and the eye, which is at (0, 0, 1).
            const f32x8 hz = lz + f32x8::splat(1.0f);
            const f32x8 length =
                f32x8::splat(1.0f) / sqrt(mul_add(lx, lx, mul_add(ly, ly, hz * hz)));
            const f32x8 cosine = mul_add(nnx, lx, mul_add(nny, ly, nnz * hz)) * length;
            const f32x8 factor = pow(max(cosine, f32x8::splat(0.0f)), specular.exponent) *
                                 intensity * f32x8::splat(specular.constant);
            const auto channel = [&](float color) {
                return min(max(factor * f32x8::splat(color), f32x8::splat(0.0f)),
                           f32x8::splat(1.0f));
            };
            const f32x8 r = channel(red);
            const f32x8 g = channel(green);
            const f32x8 b = channel(blue);
            const f32x8 a = max(max(r, g), b);
            pixels = {r * f32x8::splat(255.0f), g * f32x8::splat(255.0f),
                      b * f32x8::splat(255.0f), a * f32x8::splat(255.0f)};
        }

        pack(pixels, out);
    });
}

/// The alpha of row `y` of the source as floats, padded by one column at each side and by eight
/// at the end.
void alpha_row(const Source& src, const IntRect& rect, size_t y, std::span<uint8_t> pixels,
               std::span<float> row) {
    src.copy_row(static_cast<int64_t>(rect.y0) + static_cast<int64_t>(y),
                 static_cast<int64_t>(rect.x0), pixels);

    for (size_t i = 0; i + 4 <= pixels.size(); i += 4) {
        row[1 + i / 4] = static_cast<float>(pixels[i + 3]) * (1.0f / 255.0f);
    }

    const size_t width = static_cast<size_t>(rect.width());

    if (width > 1) {
        row[0] = 2.0f * row[1] - row[2];
        row[width + 1] = 2.0f * row[width] - row[width - 1];
    } else {
        row[0] = row[1];
        row[2] = row[1];
    }
}

} // namespace

void lighting(const Source& src, const Target& dst, const Lighting& lighting_) {
    const IntRect rect = dst.rect();

    if (rect.is_empty()) {
        return;
    }

    const size_t width = static_cast<size_t>(rect.width());
    const size_t height = static_cast<size_t>(rect.height());
    // The rows above, at and below the current one, with a pixel of padding on each side and room
    // for reading a full chunk past the end.
    std::array<std::vector<float>, 3> rows{
        std::vector<float>(width + 10, 0.0f), std::vector<float>(width + 10, 0.0f),
        std::vector<float>(width + 10, 0.0f)};
    std::array<std::vector<float>, 2> slopes{std::vector<float>(width + 8, 0.0f),
                                             std::vector<float>(width + 8, 0.0f)};
    std::vector<uint8_t> pixels(width * 4, 0);

    alpha_row(src, rect, 0, pixels, rows[1]);

    if (height > 1) {
        alpha_row(src, rect, 1, pixels, rows[2]);
    }

    Target target = dst;
    RowsMut rows_mut = target.rows_mut();
    size_t y = 0;

    while (std::optional<RowMut> row = rows_mut.next()) {
        if (y > 0) {
            std::rotate(rows.begin(), rows.begin() + 1, rows.end());

            if (y + 1 < height) {
                alpha_row(src, rect, y + 1, pixels, rows[2]);
            }
        }

        const std::optional<std::span<const float>> above =
            y > 0 ? std::optional(std::span<const float>(rows[0])) : std::nullopt;
        const std::optional<std::span<const float>> below =
            y + 1 < height ? std::optional(std::span<const float>(rows[2])) : std::nullopt;

        gradient(above, rows[1], below, width, slopes[0], slopes[1]);
        shade(lighting_, rect, y, rows[1], slopes[0], slopes[1], row->bytes);
        y += 1;
    }
}

} // namespace filtra_kernels
