// Pipeline context types
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <array>
#include "color.hpp"
#include "floating_point.hpp"
#include "transform.hpp"
#include "wide/mod.hpp"
#include "shaders/mod.hpp"

namespace tiny_skia::pipeline {

struct AAMaskCtx {
    std::array<uint8_t, 2> pixels{0, 0};
    uint32_t stride = 0;
    size_t shift = 0;

    std::array<uint8_t, 2> copy_at_xy(size_t dx, size_t dy, size_t tail) const {
        size_t offset = (static_cast<size_t>(stride) * dy + dx) - shift;
        if (offset == 0 && tail == 1) return {pixels[0], 0};
        if (offset == 0 && tail == 2) return {pixels[0], pixels[1]};
        if (offset == 1 && tail == 1) return {pixels[1], 0};
        return {0, 0};
    }
};

struct MaskCtx {
    const uint8_t* data = nullptr;
    uint32_t real_width = 0;
    size_t offset(size_t dx, size_t dy) const { return static_cast<size_t>(real_width) * dy + dx; }
};

struct SamplerCtx {
    SpreadMode spread_mode = SpreadMode::Pad;
    float inv_width = 0.0f;
    float inv_height = 0.0f;
};

struct UniformColorCtx {
    float r = 0, g = 0, b = 0, a = 0;
    std::array<uint16_t, 4> rgba{0,0,0,0};
};

struct GradientColor {
    float r = 0, g = 0, b = 0, a = 0;
    static GradientColor new_(float r, float g, float b, float a) { return {r,g,b,a}; }
};

struct EvenlySpaced2StopGradientCtx {
    GradientColor factor{};
    GradientColor bias{};
};

struct GradientCtx {
    size_t len = 0;
    std::vector<GradientColor> factors;
    std::vector<GradientColor> biases;
    std::vector<tiny_skia_path::NormalizedF32> t_values;
    void push_const_color(GradientColor color) {
        factors.push_back(GradientColor::new_(0,0,0,0));
        biases.push_back(color);
    }
};

struct TwoPointConicalGradientCtx {
    wide::u32x8 mask{};
    float p0 = 0;
    float p1 = 0;
};

struct TileCtx {
    float scale = 0;
    float inv_scale = 0;
};

struct Context {
    float current_coverage = 0.0f;
    SamplerCtx sampler{};
    UniformColorCtx uniform_color{};
    EvenlySpaced2StopGradientCtx evenly_spaced_2_stop_gradient{};
    GradientCtx gradient{};
    TwoPointConicalGradientCtx two_point_conical_gradient{};
    TileCtx limit_x{};
    TileCtx limit_y{};
    Transform transform = Transform::identity();
};

} // namespace tiny_skia::pipeline
