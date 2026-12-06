// Port of filtra_kernels/src/turbulence.rs

#include "turbulence.hpp"

#include "simd.hpp"

#include <cmath>
#include <limits>
#include <vector>

namespace filtra_kernels {
namespace {

// The spec allows clamping the number of octaves (§9.21); later octaves change the result by
// less than 2^-24.
constexpr uint32_t MAX_OCTAVES = 24;

constexpr size_t B_SIZE = 0x100;
constexpr double PERLIN_N = 4096.0;

constexpr int64_t RAND_M = 2147483647;
constexpr int64_t RAND_A = 16807;
constexpr int64_t RAND_Q = 127773;
constexpr int64_t RAND_R = 2836;

/// `value as i64`: truncation towards zero, saturating at the ends like Rust's casts.
int64_t as_i64(double value) {
    if (!(value > -9223372036854775809.0)) {
        return std::numeric_limits<int64_t>::min();
    }
    if (!(value < 9223372036854775808.0)) {
        return std::numeric_limits<int64_t>::max();
    }
    return static_cast<int64_t>(value);
}

struct Lattice {
    std::array<uint8_t, B_SIZE> selector{};
    // Each entry holds the x-components of the four channels' gradients, then the y-components,
    // so one load serves all channels and the two halves add up to the dot products.
    std::array<std::array<float, 8>, B_SIZE> gradients{};

    static Lattice new_(int64_t seed);
};

int64_t setup_seed(int64_t seed) {
    const int64_t reduced = seed <= 0 ? -(seed % (RAND_M - 1)) + 1 : seed;
    return reduced < RAND_M - 1 ? reduced : RAND_M - 1;
}

int64_t random(int64_t seed) {
    const int64_t result = RAND_A * (seed % RAND_Q) - RAND_R * (seed / RAND_Q);
    return result <= 0 ? result + RAND_M : result;
}

Lattice Lattice::new_(int64_t seed) {
    int64_t state = setup_seed(seed);
    const auto next = [&state]() {
        state = random(state);
        return state;
    };
    const auto component = [&next]() {
        return static_cast<double>((next() % (2 * static_cast<int64_t>(B_SIZE))) -
                                   static_cast<int64_t>(B_SIZE)) /
               static_cast<double>(B_SIZE);
    };

    Lattice lattice;

    // The setup of SVG 1.1 (§15.24), which all implementations kept: Filter Effects 1 redraws
    // vectors that are zero or longer than 1, which gives a different pattern for a seed.
    for (size_t channel = 0; channel < 4; channel += 1) {
        for (auto& gradient : lattice.gradients) {
            const double x = component();
            const double y = component();
            const double length = std::sqrt(x * x + y * y);

            // The reference code divides a zero vector by its zero length, which gives NaN; it
            // stays zero instead.
            const double nx = length > 0.0 ? x / length : x;
            const double ny = length > 0.0 ? y / length : y;
            gradient[channel] = static_cast<float>(nx);
            gradient[channel + 4] = static_cast<float>(ny);
        }
    }

    for (size_t i = 0; i < B_SIZE; i += 1) {
        lattice.selector[i] = static_cast<uint8_t>(i);
    }

    for (size_t i = B_SIZE - 1; i > 0; i -= 1) {
        const size_t j = static_cast<size_t>(next() % static_cast<int64_t>(B_SIZE));
        std::swap(lattice.selector[i], lattice.selector[j]);
    }

    return lattice;
}

struct Stitch {
    int64_t width = 0;
    int64_t height = 0;
    int64_t wrap_x = 0;
    int64_t wrap_y = 0;
};

struct Noise {
    std::array<double, 2> frequency{};
    std::vector<std::optional<Stitch>> stitches;
    bool fractal = false;
    std::array<double, 2> origin{};

    static Noise new_(const filtra_core::Turbulence& turbulence);
};

double stitch_frequency(double frequency, double size) {
    if (frequency == 0.0) {
        return frequency;
    }

    const double low = std::floor(size * frequency) / size;
    const double high = std::ceil(size * frequency) / size;

    return frequency / low < high / frequency ? low : high;
}

Noise Noise::new_(const filtra_core::Turbulence& turbulence) {
    Noise noise;
    noise.origin = {static_cast<double>(turbulence.origin[0]),
                    static_cast<double>(turbulence.origin[1])};
    noise.frequency = {static_cast<double>(turbulence.base_frequency[0]),
                       static_cast<double>(turbulence.base_frequency[1])};
    const size_t octaves =
        turbulence.octaves < MAX_OCTAVES ? static_cast<size_t>(turbulence.octaves) : MAX_OCTAVES;
    noise.stitches.assign(octaves, std::nullopt);

    if (turbulence.stitch_tile.has_value()) {
        const filtra_core::IntRect& tile = *turbulence.stitch_tile;
        const std::array<std::array<double, 2>, 2> edges{{
            {static_cast<double>(tile.x0), static_cast<double>(tile.x1)},
            {static_cast<double>(tile.y0), static_cast<double>(tile.y1)},
        }};
        const std::array<double, 2> size{edges[0][1] - edges[0][0], edges[1][1] - edges[1][0]};

        for (size_t axis = 0; axis < 2; axis += 1) {
            const double stitched =
                stitch_frequency(std::fabs(noise.frequency[axis]), size[axis]);
            noise.frequency[axis] = std::copysign(stitched, noise.frequency[axis]);
        }

        // A negative frequency flips the noise, which then starts at the far edge of the tile.
        const std::array<double, 2> start{
            std::min((edges[0][0] - noise.origin[0]) * noise.frequency[0],
                     (edges[0][1] - noise.origin[0]) * noise.frequency[0]),
            std::min((edges[1][0] - noise.origin[1]) * noise.frequency[1],
                     (edges[1][1] - noise.origin[1]) * noise.frequency[1]),
        };
        const std::array<int64_t, 2> steps{
            as_i64(size[0] * std::fabs(noise.frequency[0]) + 0.5),
            as_i64(size[1] * std::fabs(noise.frequency[1]) + 0.5),
        };

        Stitch stitch;
        stitch.width = steps[0];
        stitch.height = steps[1];
        stitch.wrap_x = as_i64(start[0] + PERLIN_N + static_cast<double>(steps[0]));
        stitch.wrap_y = as_i64(start[1] + PERLIN_N + static_cast<double>(steps[1]));

        // The reference code's integers overflow for huge frequencies; these wrap instead.
        for (auto& octave : noise.stitches) {
            octave = stitch;
            stitch.width = static_cast<int64_t>(static_cast<uint64_t>(stitch.width) * 2u);
            stitch.height = static_cast<int64_t>(static_cast<uint64_t>(stitch.height) * 2u);
            stitch.wrap_x = static_cast<int64_t>(static_cast<uint64_t>(stitch.wrap_x) * 2u -
                                                 static_cast<uint64_t>(PERLIN_N));
            stitch.wrap_y = static_cast<int64_t>(static_cast<uint64_t>(stitch.wrap_y) * 2u -
                                                 static_cast<uint64_t>(PERLIN_N));
        }
    }

    // Where the frequency is negative, the corner with the smallest noise coordinates is the
    // right or bottom one.
    for (size_t axis = 0; axis < 2; axis += 1) {
        if (noise.frequency[axis] < 0.0) {
            noise.origin[axis] -= 1.0;
        }
    }

    noise.fractal = turbulence.fractal_noise;
    return noise;
}

/// The integer cell and the fractional offset within it.
std::pair<int64_t, float> lattice_cell(double t) {
    const double cell = std::trunc(t);
    const double offset = std::isfinite(t) ? t - cell : 0.0;
    return {as_i64(cell), static_cast<float>(offset)};
}

float s_curve(float t) { return t * t * (3.0f - 2.0f * t); }

int64_t wrap(int64_t b, int64_t wrap_at, int64_t size) {
    return b >= wrap_at ? static_cast<int64_t>(static_cast<uint64_t>(b) - static_cast<uint64_t>(size))
                        : b;
}

} // namespace

void turbulence(const Target& dst, const filtra_core::Turbulence& turbulence_) {
    const Lattice lattice = Lattice::new_(turbulence_.seed);
    const Noise noise = Noise::new_(turbulence_);

    const filtra_core::IntRect rect = dst.rect();
    const auto select = [&](uint8_t b) { return lattice.selector[b]; };

    std::vector<double> points;
    for (int64_t x = rect.x0; x < rect.x1; x += 1) {
        points.push_back((static_cast<double>(x) - noise.origin[0]) * noise.frequency[0]);
    }

    const size_t groups = (points.size() + 7) / 8;
    std::vector<float> sums(groups * 32, 0.0f);

    Target target = dst;
    RowsMut rows = target.rows_mut();

    while (std::optional<RowMut> row = rows.next()) {
        std::fill(sums.begin(), sums.end(), 0.0f);

        const double point_y =
            (static_cast<double>(row->y) - noise.origin[1]) * noise.frequency[1];
        double factor = 1.0;

        for (const auto& stitch : noise.stitches) {
            auto [by0, ry0] = lattice_cell(point_y * factor + PERLIN_N);
            int64_t by1 = static_cast<int64_t>(static_cast<uint64_t>(by0) + 1u);

            if (stitch.has_value()) {
                by0 = wrap(by0, stitch->wrap_y, stitch->height);
                by1 = wrap(by1, stitch->wrap_y, stitch->height);
            }

            const uint8_t by0_byte = static_cast<uint8_t>(by0);
            const uint8_t by1_byte = static_cast<uint8_t>(by1);
            const float sy = s_curve(ry0);
            const f32x4 ry0v = f32x4::splat(ry0);
            const f32x4 ry1v = f32x4::splat(ry0 - 1.0f);
            const float weight = static_cast<float>(1.0 / factor);

            for (size_t p = 0; p < points.size(); p += 1) {
                auto [bx0, rx0] = lattice_cell(points[p] * factor + PERLIN_N);
                int64_t bx1 = static_cast<int64_t>(static_cast<uint64_t>(bx0) + 1u);

                if (stitch.has_value()) {
                    bx0 = wrap(bx0, stitch->wrap_x, stitch->width);
                    bx1 = wrap(bx1, stitch->wrap_x, stitch->width);
                }

                const uint8_t i = select(static_cast<uint8_t>(bx0));
                const uint8_t j = select(static_cast<uint8_t>(bx1));
                const auto corner = [&](uint8_t a, uint8_t b) {
                    const auto& gradient =
                        lattice.gradients[select(static_cast<uint8_t>(a + b))];
                    return f32x8::from_slice(gradient.data());
                };
                const float sx = s_curve(rx0);
                const f32x4 rx0v = f32x4::splat(rx0);
                const f32x4 rx1v = f32x4::splat(rx0 - 1.0f);

                const f32x8 d00 = corner(i, by0_byte) * combine(rx0v, ry0v);
                const f32x8 d10 = corner(j, by0_byte) * combine(rx1v, ry0v);
                const f32x8 d01 = corner(i, by1_byte) * combine(rx0v, ry1v);
                const f32x8 d11 = corner(j, by1_byte) * combine(rx1v, ry1v);
                const f32x8 a = d00 + (d10 - d00) * f32x8::splat(sx);
                const f32x8 b = d01 + (d11 - d01) * f32x8::splat(sx);
                // The two halves of the vector add up to the dot products of the four channels.
                const auto [x, y] = split(a + (b - a) * f32x8::splat(sy));
                const f32x4 value = noise.fractal ? x + y : abs(x + y);

                f32x4 sum = f32x4::from_slice(sums.data() + p * 4);
                mul_add(value, f32x4::splat(weight), sum).store_slice(sums.data() + p * 4);
            }

            factor *= 2.0;
        }

        for_each_output_chunk(row->bytes, [&](size_t i, uint8_t* out) {
            const float* group = sums.data() + i * 32;
            const auto load = [&](size_t k) { return f32x8::from_slice(group + k * 8); };
            const f32x8 v0 = load(0);
            const f32x8 v1 = load(1);
            const f32x8 v2 = load(2);
            const f32x8 v3 = load(3);
            const f32x8 even0 = unzip_low(v0, v1);
            const f32x8 odd0 = unzip_high(v0, v1);
            const f32x8 even1 = unzip_low(v2, v3);
            const f32x8 odd1 = unzip_high(v2, v3);
            const auto channel = [&](const f32x8& c) {
                return noise.fractal ? (c + f32x8::splat(1.0f)) * f32x8::splat(0.5f) : c;
            };
            const std::array<f32x8, 4> channels{
                channel(unzip_low(even0, even1)),
                channel(unzip_low(odd0, odd1)),
                channel(unzip_high(even0, even1)),
                channel(unzip_high(odd0, odd1)),
            };

            pack(premultiply(channels), out);
        });
    }
}

} // namespace filtra_kernels
