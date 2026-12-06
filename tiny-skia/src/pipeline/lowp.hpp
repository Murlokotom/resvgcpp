// Port of tiny-skia/src/pipeline/lowp.rs

#pragma once

#include <cstddef>
#include <cstdint>
#include "geom.hpp"
#include "pixmap.hpp"
#include "wide/mod.hpp"
#include "pipeline/stage.hpp"
#include "pipeline/contexts.hpp"

namespace tiny_skia::pipeline::lowp {

inline constexpr size_t STAGE_WIDTH = 16;

struct Pipeline;
using StageFn = void(*)(Pipeline*);
using u16x16 = wide::u16x16;
using f32x8 = wide::f32x8;

struct Pipeline {
    const StageFn* program = nullptr;
    size_t index = 0;
    const ScreenIntRect* rect = nullptr;
    AAMaskCtx aa_mask_ctx{};
    MaskCtx mask_ctx{};
    Context* ctx = nullptr;
    SubPixmapMut* pixmap_dst = nullptr;

    float dx = 0, dy = 0;
    u16x16 r{}, g{}, b{}, a{};
    u16x16 dr{}, dg{}, db{}, da{};
    f32x8 x0{}, y0{}, x1{}, y1{};
    size_t tail = 0;
};

void start(const StageFn* functions, const StageFn* tail_functions, const ScreenIntRect* rect,
           AAMaskCtx aa_mask_ctx, MaskCtx mask_ctx, Context* ctx, SubPixmapMut* pixmap_dst);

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

} // namespace tiny_skia::pipeline::lowp
