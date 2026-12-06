// Port of tiny-skia/src/pipeline/highp.rs

#pragma once

#include <cstddef>
#include <cstdint>
#include <array>
#include "geom.hpp"
#include "pixmap.hpp"
#include "color.hpp"
#include "wide/mod.hpp"
#include "pipeline/stage.hpp"
#include "pipeline/contexts.hpp"

namespace tiny_skia::pipeline::highp {

inline constexpr size_t STAGE_WIDTH = 8;

struct Pipeline;
using StageFn = void(*)(Pipeline*);
using f32x8 = wide::f32x8;

struct Pipeline {
    const StageFn* program = nullptr;
    size_t index = 0;
    PixmapRef pixmap_src{};
    SubPixmapMut* pixmap_dst = nullptr;
    Context* ctx = nullptr;
    MaskCtx mask_ctx{};
    AAMaskCtx aa_mask_ctx{};
    f32x8 r{}, g{}, b{}, a{};
    f32x8 dr{}, dg{}, db{}, da{};
    size_t tail = 0;
    size_t dx = 0;
    size_t dy = 0;
};

void start(const StageFn* functions, const StageFn* tail_functions, const ScreenIntRect* rect,
           AAMaskCtx aa_mask_ctx, MaskCtx mask_ctx, Context* ctx, PixmapRef pixmap_src, SubPixmapMut* pixmap_dst);

void just_return(Pipeline*);
void null_fn(Pipeline*);
void load_dst(Pipeline*);
void load_dst_tail(Pipeline*);
void store(Pipeline*);
void store_tail(Pipeline*);
void load_dst_u8(Pipeline*);
void load_dst_u8_tail(Pipeline*);
void store_u8(Pipeline*);
void store_u8_tail(Pipeline*);
void source_over_rgba(Pipeline*);
void source_over_rgba_tail(Pipeline*);

inline bool fn_ptr_eq(StageFn a, StageFn b) { return a == b; }
inline const void* fn_ptr(StageFn a) { return reinterpret_cast<const void*>(a); }

extern StageFn STAGES[];

} // namespace tiny_skia::pipeline::highp
