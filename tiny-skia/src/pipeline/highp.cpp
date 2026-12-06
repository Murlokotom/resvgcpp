#include "pipeline/highp.hpp"
#include "pipeline/mod.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace tiny_skia::pipeline::highp {

static inline f32x8 splat(float v) { return f32x8::splat(v); }
static inline f32x8 f32x8_default() { return f32x8(); }

static inline f32x8 mad(f32x8 f, f32x8 m, f32x8 a) { return f * m + a; }

static inline f32x8 lerp(f32x8 from, f32x8 to, f32x8 t) {
    return mad(to - from, t, from);
}

static inline f32x8 inv(f32x8 x) { return splat(1.0f) - x; }
static inline f32x8 two(f32x8 v) { return v + v; }

static void next_stage(Pipeline* p) {
    auto fn = p->program[p->index++];
    fn(p);
}

static inline void load_8888(const PremultipliedColorU8* src, f32x8* r, f32x8* g, f32x8* b, f32x8* a) {
    // src has STAGE_WIDTH pixels
    // Rust loads the 32 bytes as one vector and extracts each channel with
    // shifts, which is what `f32x8::from([...])` compiles to (the array is
    // `cast`, i.e. a plain 32-byte load). Reading the eight structs channel by
    // channel instead made GCC build the bytes with a shift/or chain per lane -
    // measured 4x slower than the vector form.
    float rr[8], gg[8], bb[8], aa[8];
#if defined(__AVX2__)
    const __m256i px = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src));
    const __m256i channel_mask = _mm256_set1_epi32(0xff);
    const __m256 scale = _mm256_set1_ps(1.0f / 255.0f);
    const auto channel = [&](int shift) {
        const __m256i v = shift != 0 ? _mm256_srli_epi32(px, shift) : px;
        return _mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_and_si256(v, channel_mask)), scale);
    };
    _mm256_storeu_ps(rr, channel(0));
    _mm256_storeu_ps(gg, channel(8));
    _mm256_storeu_ps(bb, channel(16));
    _mm256_storeu_ps(aa, channel(24));
#else
    for (int i = 0; i < 8; ++i) {
        rr[i] = src[i].r * (1.0f / 255.0f);
        gg[i] = src[i].g * (1.0f / 255.0f);
        bb[i] = src[i].b * (1.0f / 255.0f);
        aa[i] = src[i].a * (1.0f / 255.0f);
    }
#endif
    *r = f32x8(wide::f32x4(std::array<float,4>{rr[0],rr[1],rr[2],rr[3]}), wide::f32x4(std::array<float,4>{rr[4],rr[5],rr[6],rr[7]}));
    *g = f32x8(wide::f32x4(std::array<float,4>{gg[0],gg[1],gg[2],gg[3]}), wide::f32x4(std::array<float,4>{gg[4],gg[5],gg[6],gg[7]}));
    *b = f32x8(wide::f32x4(std::array<float,4>{bb[0],bb[1],bb[2],bb[3]}), wide::f32x4(std::array<float,4>{bb[4],bb[5],bb[6],bb[7]}));
    *a = f32x8(wide::f32x4(std::array<float,4>{aa[0],aa[1],aa[2],aa[3]}), wide::f32x4(std::array<float,4>{aa[4],aa[5],aa[6],aa[7]}));
}

static inline void load_8888_tail(size_t tail, const PremultipliedColorU8* src, f32x8* r, f32x8* g, f32x8* b, f32x8* a) {
    float rr[8] = {0}, gg[8] = {0}, bb[8] = {0}, aa[8] = {0};
    for (size_t i = 0; i < tail && i < 8; ++i) {
        rr[i] = src[i].r * (1.0f / 255.0f);
        gg[i] = src[i].g * (1.0f / 255.0f);
        bb[i] = src[i].b * (1.0f / 255.0f);
        aa[i] = src[i].a * (1.0f / 255.0f);
    }
    *r = f32x8(wide::f32x4(std::array<float,4>{rr[0],rr[1],rr[2],rr[3]}), wide::f32x4(std::array<float,4>{rr[4],rr[5],rr[6],rr[7]}));
    *g = f32x8(wide::f32x4(std::array<float,4>{gg[0],gg[1],gg[2],gg[3]}), wide::f32x4(std::array<float,4>{gg[4],gg[5],gg[6],gg[7]}));
    *b = f32x8(wide::f32x4(std::array<float,4>{bb[0],bb[1],bb[2],bb[3]}), wide::f32x4(std::array<float,4>{bb[4],bb[5],bb[6],bb[7]}));
    *a = f32x8(wide::f32x4(std::array<float,4>{aa[0],aa[1],aa[2],aa[3]}), wide::f32x4(std::array<float,4>{aa[4],aa[5],aa[6],aa[7]}));
}

// `unnorm` is `#[inline(always)]` upstream, but GCC treats the `min`/`max` chain
// as too large to inline on its own; `store_8888` calls it four times per stage.
static inline __attribute__((always_inline)) wide::i32x8 unnorm(const f32x8& v) {
    return (v.max(f32x8_default()).min(splat(1.0f)) * splat(255.0f)).round_int();
}

static inline void store_8888(const f32x8& r, const f32x8& g, const f32x8& b, const f32x8& a, PremultipliedColorU8* dst) {
    auto ri = unnorm(r); auto gi = unnorm(g); auto bi = unnorm(b); auto ai = unnorm(a);
    for (int i = 0; i < 4; ++i)
        dst[i] = PremultipliedColorU8::from_rgba_unchecked((uint8_t)ri.lo.v[i], (uint8_t)gi.lo.v[i], (uint8_t)bi.lo.v[i], (uint8_t)ai.lo.v[i]);
    for (int i = 0; i < 4; ++i)
        dst[i+4] = PremultipliedColorU8::from_rgba_unchecked((uint8_t)ri.hi.v[i], (uint8_t)gi.hi.v[i], (uint8_t)bi.hi.v[i], (uint8_t)ai.hi.v[i]);
}

static inline void store_8888_tail(const f32x8& r, const f32x8& g, const f32x8& b, const f32x8& a, size_t tail, PremultipliedColorU8* dst) {
    auto ri = unnorm(r); auto gi = unnorm(g); auto bi = unnorm(b); auto ai = unnorm(a);
    for (size_t i = 0; i < tail && i < 8; ++i) {
        int idx = (int)i;
        int32_t rv = idx < 4 ? ri.lo.v[idx] : ri.hi.v[idx-4];
        int32_t gv = idx < 4 ? gi.lo.v[idx] : gi.hi.v[idx-4];
        int32_t bv = idx < 4 ? bi.lo.v[idx] : bi.hi.v[idx-4];
        int32_t av = idx < 4 ? ai.lo.v[idx] : ai.hi.v[idx-4];
        dst[i] = PremultipliedColorU8::from_rgba_unchecked((uint8_t)rv, (uint8_t)gv, (uint8_t)bv, (uint8_t)av);
    }
}

void start(const StageFn* functions, const StageFn* tail_functions, const ScreenIntRect* rect,
           AAMaskCtx aa_mask_ctx, MaskCtx mask_ctx, Context* ctx, PixmapRef pixmap_src, SubPixmapMut* pixmap_dst) {
    if (!functions || !rect || !ctx || !pixmap_dst) return;
    Pipeline p{};
    p.pixmap_src = pixmap_src;
    p.pixmap_dst = pixmap_dst;
    p.mask_ctx = mask_ctx;
    p.aa_mask_ctx = aa_mask_ctx;
    p.ctx = ctx;

    for (uint32_t y = rect->y(); y < rect->bottom(); ++y) {
        size_t x = rect->x();
        size_t end = rect->right();

        p.program = functions;
        while (x + STAGE_WIDTH <= end) {
            p.index = 0;
            p.dx = x;
            p.dy = y;
            p.tail = STAGE_WIDTH;
            next_stage(&p);
            x += STAGE_WIDTH;
        }

        if (x != end) {
            p.index = 0;
            p.program = tail_functions ? tail_functions : functions;
            p.dx = x;
            p.dy = y;
            p.tail = end - x;
            next_stage(&p);
        }
    }
}

void just_return(Pipeline*) {}
void null_fn(Pipeline*) {}

static void move_source_to_destination(Pipeline* p) {
    p->dr = p->r; p->dg = p->g; p->db = p->b; p->da = p->a;
    next_stage(p);
}
static void move_destination_to_source(Pipeline* p) {
    p->r = p->dr; p->g = p->dg; p->b = p->db; p->a = p->da;
    next_stage(p);
}
static void clamp_0(Pipeline* p) {
    p->r = p->r.max(f32x8_default()); p->g = p->g.max(f32x8_default());
    p->b = p->b.max(f32x8_default()); p->a = p->a.max(f32x8_default());
    next_stage(p);
}
static void clamp_a(Pipeline* p) {
    auto one = splat(1.0f);
    p->r = p->r.min(one); p->g = p->g.min(one); p->b = p->b.min(one); p->a = p->a.min(one);
    next_stage(p);
}
static void premultiply(Pipeline* p) {
    p->r = p->r * p->a; p->g = p->g * p->a; p->b = p->b * p->a;
    next_stage(p);
}
static void uniform_color(Pipeline* p) {
    auto& c = p->ctx->uniform_color;
    p->r = splat(c.r); p->g = splat(c.g); p->b = splat(c.b); p->a = splat(c.a);
    next_stage(p);
}
static void seed_shader(Pipeline* p) {
    float iota_arr[8] = {0.5f,1.5f,2.5f,3.5f,4.5f,5.5f,6.5f,7.5f};
    p->r = splat(static_cast<float>(p->dx)) + f32x8(wide::f32x4(std::array<float,4>{iota_arr[0],iota_arr[1],iota_arr[2],iota_arr[3]}), wide::f32x4(std::array<float,4>{iota_arr[4],iota_arr[5],iota_arr[6],iota_arr[7]}));
    p->g = splat(static_cast<float>(p->dy) + 0.5f);
    p->b = splat(1.0f);
    p->a = f32x8_default();
    p->dr = f32x8_default(); p->dg = f32x8_default(); p->db = f32x8_default(); p->da = f32x8_default();
    next_stage(p);
}

void load_dst(Pipeline* p) {
    auto* src = p->pixmap_dst->slice4_at_xy(p->dx, p->dy);
    load_8888(src, &p->dr, &p->dg, &p->db, &p->da);
    next_stage(p);
}
void load_dst_tail(Pipeline* p) {
    auto* src = p->pixmap_dst->slice_at_xy(p->dx, p->dy);
    load_8888_tail(p->tail, src, &p->dr, &p->dg, &p->db, &p->da);
    next_stage(p);
}
void store(Pipeline* p) {
    auto* dst = p->pixmap_dst->slice4_at_xy(p->dx, p->dy);
    store_8888(p->r, p->g, p->b, p->a, dst);
    next_stage(p);
}
void store_tail(Pipeline* p) {
    auto* dst = p->pixmap_dst->slice_at_xy(p->dx, p->dy);
    store_8888_tail(p->r, p->g, p->b, p->a, p->tail, dst);
    next_stage(p);
}

void load_dst_u8(Pipeline* p) {
    auto* src = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    float aa[8] = {0};
    for (int i = 0; i < 8; ++i) aa[i] = src[i] * (1.0f / 255.0f);
    p->da = f32x8(wide::f32x4(std::array<float,4>{aa[0],aa[1],aa[2],aa[3]}), wide::f32x4(std::array<float,4>{aa[4],aa[5],aa[6],aa[7]}));
    p->dr = f32x8_default(); p->dg = f32x8_default(); p->db = f32x8_default();
    next_stage(p);
}
void load_dst_u8_tail(Pipeline* p) {
    auto* src = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    float aa[8] = {0};
    for (size_t i = 0; i < p->tail && i < 8; ++i) aa[i] = src[i] * (1.0f / 255.0f);
    p->da = f32x8(wide::f32x4(std::array<float,4>{aa[0],aa[1],aa[2],aa[3]}), wide::f32x4(std::array<float,4>{aa[4],aa[5],aa[6],aa[7]}));
    p->dr = f32x8_default(); p->dg = f32x8_default(); p->db = f32x8_default();
    next_stage(p);
}
void store_u8(Pipeline* p) {
    auto* dst = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    auto ai = unnorm(p->a);
    for (int i = 0; i < 4; ++i) dst[i] = (uint8_t)ai.lo.v[i];
    for (int i = 0; i < 4; ++i) dst[i+4] = (uint8_t)ai.hi.v[i];
    next_stage(p);
}
void store_u8_tail(Pipeline* p) {
    auto* dst = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    auto ai = unnorm(p->a);
    for (size_t i = 0; i < p->tail && i < 8; ++i) {
        int idx = (int)i;
        dst[i] = (uint8_t)(idx < 4 ? ai.lo.v[idx] : ai.hi.v[idx-4]);
    }
    next_stage(p);
}

void source_over_rgba(Pipeline* p) {
    auto* pixels = p->pixmap_dst->slice4_at_xy(p->dx, p->dy);
    load_8888(pixels, &p->dr, &p->dg, &p->db, &p->da);
    auto inv_a = inv(p->a);
    p->r = p->r + p->dr * inv_a;
    p->g = p->g + p->dg * inv_a;
    p->b = p->b + p->db * inv_a;
    p->a = p->a + p->da * inv_a;
    store_8888(p->r, p->g, p->b, p->a, pixels);
    next_stage(p);
}
void source_over_rgba_tail(Pipeline* p) {
    auto* pixels = p->pixmap_dst->slice_at_xy(p->dx, p->dy);
    load_8888_tail(p->tail, pixels, &p->dr, &p->dg, &p->db, &p->da);
    auto inv_a = inv(p->a);
    p->r = p->r + p->dr * inv_a;
    p->g = p->g + p->dg * inv_a;
    p->b = p->b + p->db * inv_a;
    p->a = p->a + p->da * inv_a;
    store_8888_tail(p->r, p->g, p->b, p->a, p->tail, pixels);
    next_stage(p);
}

static void load_mask_u8(Pipeline* p) {
    size_t offset = p->mask_ctx.offset(p->dx, p->dy);
    float c_arr[8] = {0};
    for (size_t i = 0; i < p->tail && i < 8; ++i) c_arr[i] = p->mask_ctx.data[offset + i] * (1.0f / 255.0f);
    auto c = f32x8(wide::f32x4(std::array<float,4>{c_arr[0],c_arr[1],c_arr[2],c_arr[3]}), wide::f32x4(std::array<float,4>{c_arr[4],c_arr[5],c_arr[6],c_arr[7]}));
    p->r = f32x8_default(); p->g = f32x8_default(); p->b = f32x8_default(); p->a = c;
    next_stage(p);
}

static void mask_u8(Pipeline* p) {
    size_t offset = p->mask_ctx.offset(p->dx, p->dy);
    float c_arr[8] = {0};
    for (size_t i = 0; i < p->tail && i < 8; ++i) c_arr[i] = p->mask_ctx.data[offset + i] * (1.0f / 255.0f);
    auto c = f32x8(wide::f32x4(std::array<float,4>{c_arr[0],c_arr[1],c_arr[2],c_arr[3]}), wide::f32x4(std::array<float,4>{c_arr[4],c_arr[5],c_arr[6],c_arr[7]}));
    bool all_zero = true;
    for (size_t i = 0; i < p->tail && i < 8; ++i) if (c_arr[i] != 0.0f) { all_zero = false; break; }
    if (all_zero) return;
    p->r = p->r * c; p->g = p->g * c; p->b = p->b * c; p->a = p->a * c;
    next_stage(p);
}

static void scale_u8(Pipeline* p) {
    auto data = p->aa_mask_ctx.copy_at_xy(p->dx, p->dy, p->tail);
    float c_arr[8] = {0};
    for (int i = 0; i < 2 && (size_t)i < p->tail; ++i) c_arr[i] = data[i] * (1.0f / 255.0f);
    auto c = f32x8(wide::f32x4(std::array<float,4>{c_arr[0],c_arr[1],c_arr[2],c_arr[3]}), wide::f32x4(std::array<float,4>{c_arr[4],c_arr[5],c_arr[6],c_arr[7]}));
    p->r = p->r * c; p->g = p->g * c; p->b = p->b * c; p->a = p->a * c;
    next_stage(p);
}

static void lerp_u8(Pipeline* p) {
    auto data = p->aa_mask_ctx.copy_at_xy(p->dx, p->dy, p->tail);
    float c_arr[8] = {0};
    for (int i = 0; i < 2 && (size_t)i < p->tail; ++i) c_arr[i] = data[i] * (1.0f / 255.0f);
    auto c = f32x8(wide::f32x4(std::array<float,4>{c_arr[0],c_arr[1],c_arr[2],c_arr[3]}), wide::f32x4(std::array<float,4>{c_arr[4],c_arr[5],c_arr[6],c_arr[7]}));
    p->r = lerp(p->dr, p->r, c);
    p->g = lerp(p->dg, p->g, c);
    p->b = lerp(p->db, p->b, c);
    p->a = lerp(p->da, p->a, c);
    next_stage(p);
}

static void scale_1_float(Pipeline* p) {
    auto c = splat(p->ctx->current_coverage);
    p->r = p->r * c; p->g = p->g * c; p->b = p->b * c; p->a = p->a * c;
    next_stage(p);
}

static void lerp_1_float(Pipeline* p) {
    auto c = splat(p->ctx->current_coverage);
    p->r = lerp(p->dr, p->r, c);
    p->g = lerp(p->dg, p->g, c);
    p->b = lerp(p->db, p->b, c);
    p->a = lerp(p->da, p->a, c);
    next_stage(p);
}

static inline float ulp_sub(float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    u -= 1;
    std::memcpy(&v, &u, 4);
    return v;
}

static void gather(Pipeline* p) {
    float w = ulp_sub(static_cast<float>(p->pixmap_src.width()));
    float h = ulp_sub(static_cast<float>(p->pixmap_src.height()));
    auto x = p->r.max(f32x8_default()).min(splat(w));
    auto y = p->g.max(f32x8_default()).min(splat(h));
    auto ix = (y.trunc_int() * wide::i32x8::splat(static_cast<int32_t>(p->pixmap_src.width())) + x.trunc_int()).to_u32x8_bitcast();
    auto pixels = p->pixmap_src.gather(ix);
    load_8888(pixels.data(), &p->r, &p->g, &p->b, &p->a);
    next_stage(p);
}

static void transform(Pipeline* p) {
    auto& ts = p->ctx->transform;
    auto x = p->r;
    auto y = p->g;
    p->r = mad(x, splat(ts.sx), mad(y, splat(ts.kx), splat(ts.tx)));
    p->g = mad(x, splat(ts.ky), mad(y, splat(ts.sy), splat(ts.ty)));
    next_stage(p);
}

static inline f32x8 exclusive_reflect(f32x8 v, float limit, float inv_limit) {
    auto l = splat(limit);
    auto il = splat(inv_limit);
    auto two_l = l + l;
    auto half = splat(0.5f);
    return ((v - l) - two_l * ((v - l) * (il * half)).floor() - l).abs();
}

static inline f32x8 exclusive_repeat(f32x8 v, float limit, float inv_limit) {
    return v - (v * splat(inv_limit)).floor() * splat(limit);
}

static void reflect(Pipeline* p) {
    p->r = exclusive_reflect(p->r, p->ctx->limit_x.scale, p->ctx->limit_x.inv_scale);
    p->g = exclusive_reflect(p->g, p->ctx->limit_y.scale, p->ctx->limit_y.inv_scale);
    next_stage(p);
}

static void repeat(Pipeline* p) {
    p->r = exclusive_repeat(p->r, p->ctx->limit_x.scale, p->ctx->limit_x.inv_scale);
    p->g = exclusive_repeat(p->g, p->ctx->limit_y.scale, p->ctx->limit_y.inv_scale);
    next_stage(p);
}

static inline f32x8 tile_x(f32x8 v, SpreadMode mode, float limit, float inv_limit) {
    if (mode == SpreadMode::Pad) return v;
    if (mode == SpreadMode::Repeat) return exclusive_repeat(v, limit, inv_limit);
    return exclusive_reflect(v, limit, inv_limit);
}

static inline void sample_pixmap(Pipeline* p, f32x8 x, f32x8 y, f32x8* r, f32x8* g, f32x8* b, f32x8* a) {
    x = tile_x(x, p->ctx->sampler.spread_mode, static_cast<float>(p->pixmap_src.width()), p->ctx->sampler.inv_width);
    y = tile_x(y, p->ctx->sampler.spread_mode, static_cast<float>(p->pixmap_src.height()), p->ctx->sampler.inv_height);
    float w = ulp_sub(static_cast<float>(p->pixmap_src.width()));
    float h = ulp_sub(static_cast<float>(p->pixmap_src.height()));
    x = x.max(f32x8_default()).min(splat(w));
    y = y.max(f32x8_default()).min(splat(h));
    auto ix = (y.trunc_int() * wide::i32x8::splat(static_cast<int32_t>(p->pixmap_src.width())) + x.trunc_int()).to_u32x8_bitcast();
    auto pixels = p->pixmap_src.gather(ix);
    load_8888(pixels.data(), r, g, b, a);
}

static void bilinear(Pipeline* p) {
    auto x = p->r;
    auto fx = (x + splat(0.5f)).fract();
    auto y = p->g;
    auto fy = (y + splat(0.5f)).fract();
    auto one = splat(1.0f);
    f32x8 wx[2] = {one - fx, fx};
    f32x8 wy[2] = {one - fy, fy};

    p->r = f32x8_default(); p->g = f32x8_default(); p->b = f32x8_default(); p->a = f32x8_default();
    float start = -0.5f;
    auto yy = y + splat(start);
    for (int j = 0; j < 2; ++j) {
        auto xx = x + splat(start);
        for (int i = 0; i < 2; ++i) {
            f32x8 rr{}, gg{}, bb{}, aa{};
            sample_pixmap(p, xx, yy, &rr, &gg, &bb, &aa);
            auto wgt = wx[i] * wy[j];
            p->r = p->r + rr * wgt;
            p->g = p->g + gg * wgt;
            p->b = p->b + bb * wgt;
            p->a = p->a + aa * wgt;
            xx = xx + one;
        }
        yy = yy + one;
    }
    next_stage(p);
}

static inline f32x8 bicubic_near(f32x8 t) {
    // 1/18 + 9/18t + 27/18t^2 - 21/18t^3 == t ( t ( -21/18t + 27/18) + 9/18) + 1/18
    return t * (t * (splat(-21.0f/18.0f) * t + splat(27.0f/18.0f)) + splat(9.0f/18.0f)) + splat(1.0f/18.0f);
}

static inline f32x8 bicubic_far(f32x8 t) {
    // 0/18 + 0/18*t - 6/18t^2 + 7/18t^3 == t^2 (7/18t - 6/18)
    return (t * t) * (splat(7.0f/18.0f) * t + splat(-6.0f/18.0f));
}

static void bicubic(Pipeline* p) {
    auto x = p->r;
    auto fx = (x + splat(0.5f)).fract();
    auto y = p->g;
    auto fy = (y + splat(0.5f)).fract();
    auto one = splat(1.0f);
    f32x8 wx[4] = {bicubic_far(one - fx), bicubic_near(one - fx), bicubic_near(fx), bicubic_far(fx)};
    f32x8 wy[4] = {bicubic_far(one - fy), bicubic_near(one - fy), bicubic_near(fy), bicubic_far(fy)};

    p->r = f32x8_default(); p->g = f32x8_default(); p->b = f32x8_default(); p->a = f32x8_default();
    float start = -1.5f;
    auto yy = y + splat(start);
    for (int j = 0; j < 4; ++j) {
        auto xx = x + splat(start);
        for (int i = 0; i < 4; ++i) {
            f32x8 rr{}, gg{}, bb{}, aa{};
            sample_pixmap(p, xx, yy, &rr, &gg, &bb, &aa);
            auto wgt = wx[i] * wy[j];
            p->r = p->r + rr * wgt;
            p->g = p->g + gg * wgt;
            p->b = p->b + bb * wgt;
            p->a = p->a + aa * wgt;
            xx = xx + one;
        }
        yy = yy + one;
    }
    next_stage(p);
}

static void pad_x1(Pipeline* p) {
    p->r = p->r.normalize();
    next_stage(p);
}

static void reflect_x1(Pipeline* p) {
    auto one = splat(1.0f);
    auto two = splat(2.0f);
    p->r = ((p->r - one) - two * ((p->r - one) * splat(0.5f)).floor() - one).abs().normalize();
    next_stage(p);
}

static void repeat_x1(Pipeline* p) {
    p->r = (p->r - p->r.floor()).normalize();
    next_stage(p);
}

// Blend helpers: operate on premultiplied components
static void clear_stage(Pipeline* p) { p->r=f32x8_default(); p->g=f32x8_default(); p->b=f32x8_default(); p->a=f32x8_default(); next_stage(p); }
static void source_stage(Pipeline* p) { /* r,g,b,a already src */ next_stage(p); }
static void destination_stage(Pipeline* p) { p->r=p->dr; p->g=p->dg; p->b=p->db; p->a=p->da; next_stage(p); }
static void source_over(Pipeline* p) { auto ia=inv(p->a); p->r=mad(p->dr, ia, p->r); p->g=mad(p->dg, ia, p->g); p->b=mad(p->db, ia, p->b); p->a=mad(p->da, ia, p->a); next_stage(p); }
static void destination_over(Pipeline* p) { auto ida=inv(p->da); p->r=mad(p->r, ida, p->dr); p->g=mad(p->g, ida, p->dg); p->b=mad(p->b, ida, p->db); p->a=mad(p->a, ida, p->da); next_stage(p); }
static void source_in(Pipeline* p) { auto da=p->da; p->r=p->r*da; p->g=p->g*da; p->b=p->b*da; p->a=p->a*da; next_stage(p); }
static void destination_in(Pipeline* p) { auto sa=p->a; p->r=p->dr*sa; p->g=p->dg*sa; p->b=p->db*sa; p->a=p->da*sa; next_stage(p); }
static void source_out(Pipeline* p) { auto ida=inv(p->da); p->r=p->r*ida; p->g=p->g*ida; p->b=p->b*ida; p->a=p->a*ida; next_stage(p); }
static void destination_out(Pipeline* p) { auto ia=inv(p->a); p->r=p->dr*ia; p->g=p->dg*ia; p->b=p->db*ia; p->a=p->da*ia; next_stage(p); }
static void source_atop(Pipeline* p) { auto da=p->da, ia=inv(p->a); p->r=p->r*da+p->dr*ia; p->g=p->g*da+p->dg*ia; p->b=p->b*da+p->db*ia; p->a=p->da; next_stage(p); }
static void destination_atop(Pipeline* p) { auto sa=p->a, ida=inv(p->da); p->r=p->dr*sa+p->r*ida; p->g=p->dg*sa+p->g*ida; p->b=p->db*sa+p->b*ida; p->a=p->a; next_stage(p); }
static void xor_stage(Pipeline* p) { auto ia=inv(p->a), ida=inv(p->da); p->r=p->r*ida+p->dr*ia; p->g=p->g*ida+p->dg*ia; p->b=p->b*ida+p->db*ia; p->a=p->a*ida+p->da*ia; next_stage(p); }
static void plus_stage(Pipeline* p) { auto one=splat(1.0f); p->r=(p->r+p->dr).min(one); p->g=(p->g+p->dg).min(one); p->b=(p->b+p->db).min(one); p->a=(p->a+p->da).min(one); next_stage(p); }
static void modulate_stage(Pipeline* p) { p->r=p->r*p->dr; p->g=p->g*p->dg; p->b=p->b*p->db; p->a=p->a*p->da; next_stage(p); }
static void screen_stage(Pipeline* p) { p->r=p->r+p->dr-p->r*p->dr; p->g=p->g+p->dg-p->g*p->dg; p->b=p->b+p->db-p->b*p->db; p->a=p->a+p->da-p->a*p->da; next_stage(p); }
static void multiply_stage(Pipeline* p) { auto ia=inv(p->a), ida=inv(p->da); p->r=p->r*ida+p->dr*ia+p->r*p->dr; p->g=p->g*ida+p->dg*ia+p->g*p->dg; p->b=p->b*ida+p->db*ia+p->b*p->db; p->a=p->a+p->da-p->a*p->da; next_stage(p); }

static void darken(Pipeline* p) {
    auto sa=p->a, da=p->da;
    p->r = p->r + p->dr - (p->r * da).max(p->dr * sa);
    p->g = p->g + p->dg - (p->g * da).max(p->dg * sa);
    p->b = p->b + p->db - (p->b * da).max(p->db * sa);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void lighten(Pipeline* p) {
    auto sa=p->a, da=p->da;
    p->r = p->r + p->dr - (p->r * da).min(p->dr * sa);
    p->g = p->g + p->dg - (p->g * da).min(p->dg * sa);
    p->b = p->b + p->db - (p->b * da).min(p->db * sa);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void difference(Pipeline* p) {
    auto sa=p->a, da=p->da;
    p->r = p->r + p->dr - two((p->r * da).min(p->dr * sa));
    p->g = p->g + p->dg - two((p->g * da).min(p->dg * sa));
    p->b = p->b + p->db - two((p->b * da).min(p->db * sa));
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void exclusion(Pipeline* p) {
    p->r = p->r + p->dr - two(p->r * p->dr);
    p->g = p->g + p->dg - two(p->g * p->dg);
    p->b = p->b + p->db - two(p->b * p->db);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void color_burn(Pipeline* p) {
    auto f = [&](f32x8 s,f32x8 d,f32x8 sa,f32x8 da){
        return d.cmp_eq(da).blend(d + s * inv(da),
            s.cmp_eq(splat(0.0f)).blend(d * inv(sa),
                sa * (da - da.min((da - d) * sa * s.recip_fast())) + s * inv(da) + d * inv(sa)));
    };
    p->r = f(p->r,p->dr,p->a,p->da);
    p->g = f(p->g,p->dg,p->a,p->da);
    p->b = f(p->b,p->db,p->a,p->da);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void color_dodge(Pipeline* p) {
    auto f = [&](f32x8 s,f32x8 d,f32x8 sa,f32x8 da){
        return d.cmp_eq(splat(0.0f)).blend(s * inv(da),
            s.cmp_eq(sa).blend(s + d * inv(sa),
                sa * da.min((d * sa) * (sa - s).recip_fast()) + s * inv(da) + d * inv(sa)));
    };
    p->r = f(p->r,p->dr,p->a,p->da);
    p->g = f(p->g,p->dg,p->a,p->da);
    p->b = f(p->b,p->db,p->a,p->da);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void hard_light(Pipeline* p) {
    auto f = [&](f32x8 s,f32x8 d,f32x8 sa,f32x8 da){
        return s * inv(da) + d * inv(sa) + two(s).cmp_le(sa).blend(
            two(s * d), sa * da - two((da - d) * (sa - s)));
    };
    p->r = f(p->r,p->dr,p->a,p->da);
    p->g = f(p->g,p->dg,p->a,p->da);
    p->b = f(p->b,p->db,p->a,p->da);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void overlay(Pipeline* p) {
    auto f = [&](f32x8 s,f32x8 d,f32x8 sa,f32x8 da){
        return s * inv(da) + d * inv(sa) + two(d).cmp_le(da).blend(
            two(s * d), sa * da - two((da - d) * (sa - s)));
    };
    p->r = f(p->r,p->dr,p->a,p->da);
    p->g = f(p->g,p->dg,p->a,p->da);
    p->b = f(p->b,p->db,p->a,p->da);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}
static void soft_light(Pipeline* p) {
    auto f = [&](f32x8 s,f32x8 d,f32x8 sa,f32x8 da){
        auto m = da.cmp_gt(splat(0.0f)).blend(d / da, splat(0.0f));
        auto s2 = two(s);
        auto m4 = two(two(m));
        auto dark_src = d * (sa + (s2 - sa) * (splat(1.0f) - m));
        auto dark_dst = (m4 * m4 + m4) * (m - splat(1.0f)) + splat(7.0f) * m;
        auto lite_dst = m.sqrt() - m;
        auto lite_src = d * sa + da * (s2 - sa) * two(two(d)).cmp_le(da).blend(dark_dst, lite_dst);
        return s * inv(da) + d * inv(sa) + s2.cmp_le(sa).blend(dark_src, lite_src);
    };
    p->r = f(p->r,p->dr,p->a,p->da);
    p->g = f(p->g,p->dg,p->a,p->da);
    p->b = f(p->b,p->db,p->a,p->da);
    p->a = mad(p->da, inv(p->a), p->a);
    next_stage(p);
}

static inline f32x8 sat(f32x8 r, f32x8 g, f32x8 b) {
    return r.max(g.max(b)) - r.min(g.min(b));
}
static inline f32x8 lum(f32x8 r, f32x8 g, f32x8 b) {
    return r * splat(0.30f) + g * splat(0.59f) + b * splat(0.11f);
}
static inline f32x8 set_sat_scale(f32x8 c, f32x8 mn, f32x8 sat_v, f32x8 s) {
    return sat_v.cmp_eq(splat(0.0f)).blend(splat(0.0f), (c - mn) * s / sat_v);
}
static inline void set_sat(f32x8& r, f32x8& g, f32x8& b, f32x8 s) {
    auto mn = r.min(g.min(b));
    auto mx = r.max(g.max(b));
    auto sat_v = mx - mn;
    r = set_sat_scale(r, mn, sat_v, s);
    g = set_sat_scale(g, mn, sat_v, s);
    b = set_sat_scale(b, mn, sat_v, s);
}
static inline void set_lum(f32x8& r, f32x8& g, f32x8& b, f32x8 l) {
    auto diff = l - lum(r,g,b);
    r = r + diff; g = g + diff; b = b + diff;
}
static inline f32x8 clip_color_channel(f32x8 c, f32x8 l, f32x8 mn, f32x8 mx, f32x8 a) {
    c = mx.cmp_ge(splat(0.0f)).blend(c, l + (c - l) * l / (l - mn));
    c = mx.cmp_gt(a).blend(l + (c - l) * (a - l) / (mx - l), c);
    c = c.max(splat(0.0f));
    return c;
}
static inline void clip_color(f32x8& r, f32x8& g, f32x8& b, f32x8 a) {
    auto mn = r.min(g.min(b));
    auto mx = r.max(g.max(b));
    auto l = lum(r,g,b);
    r = clip_color_channel(r,l,mn,mx,a);
    g = clip_color_channel(g,l,mn,mx,a);
    b = clip_color_channel(b,l,mn,mx,a);
}

static void hue(Pipeline* p) {
    auto r=p->r, g=p->g, b=p->b, a=p->a;
    auto dr=p->dr, dg=p->dg, db=p->db, da=p->da;
    auto rr = r*a, gg = g*a, bb = b*a;
    set_sat(rr,gg,bb, sat(dr,dg,db) * a);
    set_lum(rr,gg,bb, lum(dr,dg,db) * a);
    clip_color(rr,gg,bb, a*da);
    p->r = r*inv(da) + dr*inv(a) + rr;
    p->g = g*inv(da) + dg*inv(a) + gg;
    p->b = b*inv(da) + db*inv(a) + bb;
    p->a = a + da - a*da;
    next_stage(p);
}
static void saturation(Pipeline* p) {
    auto r=p->r, g=p->g, b=p->b, a=p->a;
    auto dr=p->dr, dg=p->dg, db=p->db, da=p->da;
    auto rr = dr*a, gg = dg*a, bb = db*a;
    set_sat(rr,gg,bb, sat(r,g,b) * da);
    set_lum(rr,gg,bb, lum(dr,dg,db) * a);
    clip_color(rr,gg,bb, a*da);
    p->r = r*inv(da) + dr*inv(a) + rr;
    p->g = g*inv(da) + dg*inv(a) + gg;
    p->b = b*inv(da) + db*inv(a) + bb;
    p->a = a + da - a*da;
    next_stage(p);
}
static void color(Pipeline* p) {
    auto r=p->r, g=p->g, b=p->b, a=p->a;
    auto dr=p->dr, dg=p->dg, db=p->db, da=p->da;
    auto rr = r*da, gg = g*da, bb = b*da;
    set_lum(rr,gg,bb, lum(dr,dg,db) * a);
    clip_color(rr,gg,bb, a*da);
    p->r = r*inv(da) + dr*inv(a) + rr;
    p->g = g*inv(da) + dg*inv(a) + gg;
    p->b = b*inv(da) + db*inv(a) + bb;
    p->a = a + da - a*da;
    next_stage(p);
}
static void luminosity(Pipeline* p) {
    auto r=p->r, g=p->g, b=p->b, a=p->a;
    auto dr=p->dr, dg=p->dg, db=p->db, da=p->da;
    auto rr = dr*a, gg = dg*a, bb = db*a;
    set_lum(rr,gg,bb, lum(r,g,b) * da);
    clip_color(rr,gg,bb, a*da);
    p->r = r*inv(da) + dr*inv(a) + rr;
    p->g = g*inv(da) + dg*inv(a) + gg;
    p->b = b*inv(da) + db*inv(a) + bb;
    p->a = a + da - a*da;
    next_stage(p);
}

static void gamma_expand_2(Pipeline* p) {
    p->r = p->r * p->r; p->g = p->g * p->g; p->b = p->b * p->b;
    next_stage(p);
}
static void gamma_expand_dst_2(Pipeline* p) {
    p->dr = p->dr * p->dr; p->dg = p->dg * p->dg; p->db = p->db * p->db;
    next_stage(p);
}
static void gamma_compress_2(Pipeline* p) {
    p->r = p->r.sqrt(); p->g = p->g.sqrt(); p->b = p->b.sqrt();
    next_stage(p);
}
static void gamma_expand_22(Pipeline* p) {
    p->r = p->r.powf(2.2f); p->g = p->g.powf(2.2f); p->b = p->b.powf(2.2f);
    next_stage(p);
}
static void gamma_expand_dst_22(Pipeline* p) {
    p->dr = p->dr.powf(2.2f); p->dg = p->dg.powf(2.2f); p->db = p->db.powf(2.2f);
    next_stage(p);
}
static void gamma_compress_22(Pipeline* p) {
    p->r = p->r.powf(0.45454545f); p->g = p->g.powf(0.45454545f); p->b = p->b.powf(0.45454545f);
    next_stage(p);
}
static inline f32x8 srgb_expand(f32x8 x) {
    auto small = x.cmp_le(splat(0.04045f));
    auto linear = x / splat(12.92f);
    auto exp = ((x + splat(0.055f)) / splat(1.055f)).powf(2.4f);
    return small.blend(linear, exp);
}
static inline f32x8 srgb_compress(f32x8 x) {
    auto small = x.cmp_le(splat(0.0031308f));
    auto linear = x * splat(12.92f);
    auto exp = x.powf(0.416666666f) * splat(1.055f) - splat(0.055f);
    return small.blend(linear, exp);
}
static void gamma_expand_srgb(Pipeline* p) {
    p->r = srgb_expand(p->r); p->g = srgb_expand(p->g); p->b = srgb_expand(p->b);
    next_stage(p);
}
static void gamma_expand_dst_srgb(Pipeline* p) {
    p->dr = srgb_expand(p->dr); p->dg = srgb_expand(p->dg); p->db = srgb_expand(p->db);
    next_stage(p);
}
static void gamma_compress_srgb(Pipeline* p) {
    p->r = srgb_compress(p->r); p->g = srgb_compress(p->g); p->b = srgb_compress(p->b);
    next_stage(p);
}

static void gradient(Pipeline* p) {
    auto& ctx = p->ctx->gradient;
    // N.B. The loop starts at 1 because idx 0 is the color to use before the first stop.
    float t[8] = {p->r.lo.v[0],p->r.lo.v[1],p->r.lo.v[2],p->r.lo.v[3],p->r.hi.v[0],p->r.hi.v[1],p->r.hi.v[2],p->r.hi.v[3]};
    uint32_t idx_arr[8] = {0,0,0,0,0,0,0,0};
    for (size_t i = 1; i < ctx.len; ++i) {
        float tt = ctx.t_values[i].get();
        for (int j = 0; j < 8; ++j) idx_arr[j] += (t[j] >= tt) ? 1u : 0u;
    }
    auto gather_f = [&](auto getf) -> f32x8 {
        float v[8];
        for (int j=0;j<8;++j) { size_t k = idx_arr[j]; if (k >= ctx.factors.size()) k = ctx.factors.size()-1; v[j]=getf(ctx.factors[k]); }
        return f32x8(wide::f32x4(std::array<float,4>{v[0],v[1],v[2],v[3]}), wide::f32x4(std::array<float,4>{v[4],v[5],v[6],v[7]}));
    };
    auto gather_b = [&](auto getf) -> f32x8 {
        float v[8];
        for (int j=0;j<8;++j) { size_t k = idx_arr[j]; if (k >= ctx.biases.size()) k = ctx.biases.size()-1; v[j]=getf(ctx.biases[k]); }
        return f32x8(wide::f32x4(std::array<float,4>{v[0],v[1],v[2],v[3]}), wide::f32x4(std::array<float,4>{v[4],v[5],v[6],v[7]}));
    };
    auto fr = gather_f([](const GradientColor& c){return c.r;});
    auto fg = gather_f([](const GradientColor& c){return c.g;});
    auto fb = gather_f([](const GradientColor& c){return c.b;});
    auto fa = gather_f([](const GradientColor& c){return c.a;});
    auto br = gather_b([](const GradientColor& c){return c.r;});
    auto bg = gather_b([](const GradientColor& c){return c.g;});
    auto bb = gather_b([](const GradientColor& c){return c.b;});
    auto ba = gather_b([](const GradientColor& c){return c.a;});
    auto tv = p->r;
    p->r = mad(tv, fr, br);
    p->g = mad(tv, fg, bg);
    p->b = mad(tv, fb, bb);
    p->a = mad(tv, fa, ba);
    next_stage(p);
}

static void evenly_spaced_2_stop_gradient(Pipeline* p) {
    auto& ctx = p->ctx->evenly_spaced_2_stop_gradient;
    auto t = p->r;
    p->r = mad(t, splat(ctx.factor.r), splat(ctx.bias.r));
    p->g = mad(t, splat(ctx.factor.g), splat(ctx.bias.g));
    p->b = mad(t, splat(ctx.factor.b), splat(ctx.bias.b));
    p->a = mad(t, splat(ctx.factor.a), splat(ctx.bias.a));
    next_stage(p);
}

static void xy_to_unit_angle(Pipeline* p) {
    auto x = p->r;
    auto y = p->g;
    auto x_abs = x.abs();
    auto y_abs = y.abs();
    auto slope = x_abs.min(y_abs) / x_abs.max(y_abs);
    auto s = slope * slope;
    auto phi = slope
        * (splat(0.15912117063999176025390625f)
           + s * (splat(-5.185396969318389892578125e-2f)
                  + s * (splat(2.476101927459239959716796875e-2f)
                         + s * (splat(-7.0547382347285747528076171875e-3f)))));
    phi = x_abs.cmp_lt(y_abs).blend(splat(0.25f) - phi, phi);
    phi = x.cmp_lt(splat(0.0f)).blend(splat(0.5f) - phi, phi);
    phi = y.cmp_lt(splat(0.0f)).blend(splat(1.0f) - phi, phi);
    phi = phi.cmp_ne(phi).blend(splat(0.0f), phi);
    p->r = phi;
    next_stage(p);
}

static void xy_to_radius(Pipeline* p) {
    auto x2 = p->r * p->r;
    auto y2 = p->g * p->g;
    p->r = (x2 + y2).sqrt();
    next_stage(p);
}

static inline wide::u32x8 cond_to_mask(wide::u32x8 cond) {
    uint32_t c[8] = {cond.lo.v[0],cond.lo.v[1],cond.lo.v[2],cond.lo.v[3],cond.hi.v[0],cond.hi.v[1],cond.hi.v[2],cond.hi.v[3]};
    auto m = [](uint32_t v)->uint32_t { return v != 0 ? ~0u : 0u; };
    return wide::u32x8(wide::u32x4(std::array<uint32_t,4>{m(c[0]),m(c[1]),m(c[2]),m(c[3])}),
                       wide::u32x4(std::array<uint32_t,4>{m(c[4]),m(c[5]),m(c[6]),m(c[7])}));
}

static void xy_to_2pt_conical_focal_on_circle(Pipeline* p) {
    auto x = p->r;
    auto y = p->g;
    p->r = x + y * y / x;
    next_stage(p);
}

static void xy_to_2pt_conical_well_behaved(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto x = p->r;
    auto y = p->g;
    p->r = (x * x + y * y).sqrt() - x * splat(ctx.p0);
    next_stage(p);
}

static void xy_to_2pt_conical_greater(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto x = p->r;
    auto y = p->g;
    p->r = (x * x - y * y).sqrt() - x * splat(ctx.p0);
    next_stage(p);
}

static void xy_to_2pt_conical_smaller(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto x = p->r;
    auto y = p->g;
    p->r = (splat(0.0f) - (x * x - y * y).sqrt()) - x * splat(ctx.p0);
    next_stage(p);
}

static void xy_to_2pt_conical_strip(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto x = p->r;
    auto y = p->g;
    p->r = x + (splat(ctx.p0) - y * y).sqrt();
    next_stage(p);
}

static void mask_2pt_conical_nan(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto t = p->r;
    auto is_degenerate = t.cmp_ne(t);
    p->r = is_degenerate.blend(splat(0.0f), t);
    ctx.mask = cond_to_mask(~is_degenerate.to_u32x8_bitcast());
    next_stage(p);
}

static void mask_2pt_conical_degenerates(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto t = p->r;
    auto is_degenerate = t.cmp_le(splat(0.0f)) | t.cmp_ne(t);
    p->r = is_degenerate.blend(splat(0.0f), t);
    ctx.mask = cond_to_mask(~is_degenerate.to_u32x8_bitcast());
    next_stage(p);
}

static void apply_vector_mask(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    p->r = (p->r.to_u32x8_bitcast() & ctx.mask).to_f32x8_bitcast();
    p->g = (p->g.to_u32x8_bitcast() & ctx.mask).to_f32x8_bitcast();
    p->b = (p->b.to_u32x8_bitcast() & ctx.mask).to_f32x8_bitcast();
    p->a = (p->a.to_u32x8_bitcast() & ctx.mask).to_f32x8_bitcast();
    next_stage(p);
}

static void alter_2pt_conical_compensate_focal(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    p->r = p->r + splat(ctx.p1);
    next_stage(p);
}

static void alter_2pt_conical_unswap(Pipeline* p) {
    p->r = splat(1.0f) - p->r;
    next_stage(p);
}

static void negate_x(Pipeline* p) {
    p->r = -p->r;
    next_stage(p);
}

static void apply_concentric_scale_bias(Pipeline* p) {
    auto& ctx = p->ctx->two_point_conical_gradient;
    auto x = p->r;
    p->r = x * splat(ctx.p0) + splat(ctx.p1);
    next_stage(p);
}

static void unsupported(Pipeline*) { /* TODO */ }

StageFn STAGES[STAGES_COUNT] = {};
static bool stages_init = false;
static void init_stages() {
    if (stages_init) return;
    for (size_t i = 0; i < STAGES_COUNT; ++i) STAGES[i] = unsupported;
    STAGES[static_cast<size_t>(Stage::MoveSourceToDestination)] = move_source_to_destination;
    STAGES[static_cast<size_t>(Stage::MoveDestinationToSource)] = move_destination_to_source;
    STAGES[static_cast<size_t>(Stage::Clamp0)] = clamp_0;
    STAGES[static_cast<size_t>(Stage::ClampA)] = clamp_a;
    STAGES[static_cast<size_t>(Stage::Premultiply)] = premultiply;
    STAGES[static_cast<size_t>(Stage::UniformColor)] = uniform_color;
    STAGES[static_cast<size_t>(Stage::SeedShader)] = seed_shader;
    STAGES[static_cast<size_t>(Stage::LoadDestination)] = load_dst;
    STAGES[static_cast<size_t>(Stage::Store)] = store;
    STAGES[static_cast<size_t>(Stage::LoadDestinationU8)] = load_dst_u8;
    STAGES[static_cast<size_t>(Stage::StoreU8)] = store_u8;
    STAGES[static_cast<size_t>(Stage::Gather)] = gather;
    STAGES[static_cast<size_t>(Stage::LoadMaskU8)] = load_mask_u8;
    STAGES[static_cast<size_t>(Stage::MaskU8)] = mask_u8;
    STAGES[static_cast<size_t>(Stage::ScaleU8)] = scale_u8;
    STAGES[static_cast<size_t>(Stage::LerpU8)] = lerp_u8;
    STAGES[static_cast<size_t>(Stage::Scale1Float)] = scale_1_float;
    STAGES[static_cast<size_t>(Stage::Lerp1Float)] = lerp_1_float;
    STAGES[static_cast<size_t>(Stage::DestinationAtop)] = destination_atop;
    STAGES[static_cast<size_t>(Stage::DestinationIn)] = destination_in;
    STAGES[static_cast<size_t>(Stage::DestinationOut)] = destination_out;
    STAGES[static_cast<size_t>(Stage::DestinationOver)] = destination_over;
    STAGES[static_cast<size_t>(Stage::SourceAtop)] = source_atop;
    STAGES[static_cast<size_t>(Stage::SourceIn)] = source_in;
    STAGES[static_cast<size_t>(Stage::SourceOut)] = source_out;
    STAGES[static_cast<size_t>(Stage::SourceOver)] = source_over;
    STAGES[static_cast<size_t>(Stage::Clear)] = clear_stage;
    STAGES[static_cast<size_t>(Stage::Modulate)] = modulate_stage;
    STAGES[static_cast<size_t>(Stage::Multiply)] = multiply_stage;
    STAGES[static_cast<size_t>(Stage::Plus)] = plus_stage;
    STAGES[static_cast<size_t>(Stage::Screen)] = screen_stage;
    STAGES[static_cast<size_t>(Stage::Xor)] = xor_stage;
    STAGES[static_cast<size_t>(Stage::ColorBurn)] = color_burn;
    STAGES[static_cast<size_t>(Stage::ColorDodge)] = color_dodge;
    STAGES[static_cast<size_t>(Stage::Darken)] = darken;
    STAGES[static_cast<size_t>(Stage::Difference)] = difference;
    STAGES[static_cast<size_t>(Stage::Exclusion)] = exclusion;
    STAGES[static_cast<size_t>(Stage::HardLight)] = hard_light;
    STAGES[static_cast<size_t>(Stage::Lighten)] = lighten;
    STAGES[static_cast<size_t>(Stage::Overlay)] = overlay;
    STAGES[static_cast<size_t>(Stage::SoftLight)] = soft_light;
    STAGES[static_cast<size_t>(Stage::Hue)] = hue;
    STAGES[static_cast<size_t>(Stage::Saturation)] = saturation;
    STAGES[static_cast<size_t>(Stage::Color)] = color;
    STAGES[static_cast<size_t>(Stage::Luminosity)] = luminosity;
    STAGES[static_cast<size_t>(Stage::SourceOverRgba)] = source_over_rgba;
    STAGES[static_cast<size_t>(Stage::Transform)] = transform;
    STAGES[static_cast<size_t>(Stage::Reflect)] = reflect;
    STAGES[static_cast<size_t>(Stage::Repeat)] = repeat;
    STAGES[static_cast<size_t>(Stage::Bilinear)] = bilinear;
    STAGES[static_cast<size_t>(Stage::Bicubic)] = bicubic;
    STAGES[static_cast<size_t>(Stage::PadX1)] = pad_x1;
    STAGES[static_cast<size_t>(Stage::ReflectX1)] = reflect_x1;
    STAGES[static_cast<size_t>(Stage::RepeatX1)] = repeat_x1;
    STAGES[static_cast<size_t>(Stage::GammaExpand2)] = gamma_expand_2;
    STAGES[static_cast<size_t>(Stage::GammaExpandDestination2)] = gamma_expand_dst_2;
    STAGES[static_cast<size_t>(Stage::GammaCompress2)] = gamma_compress_2;
    STAGES[static_cast<size_t>(Stage::GammaExpand22)] = gamma_expand_22;
    STAGES[static_cast<size_t>(Stage::GammaExpandDestination22)] = gamma_expand_dst_22;
    STAGES[static_cast<size_t>(Stage::GammaCompress22)] = gamma_compress_22;
    STAGES[static_cast<size_t>(Stage::GammaExpandSrgb)] = gamma_expand_srgb;
    STAGES[static_cast<size_t>(Stage::GammaExpandDestinationSrgb)] = gamma_expand_dst_srgb;
    STAGES[static_cast<size_t>(Stage::GammaCompressSrgb)] = gamma_compress_srgb;
    STAGES[static_cast<size_t>(Stage::Gradient)] = gradient;
    STAGES[static_cast<size_t>(Stage::EvenlySpaced2StopGradient)] = evenly_spaced_2_stop_gradient;
    STAGES[static_cast<size_t>(Stage::XYToUnitAngle)] = xy_to_unit_angle;
    STAGES[static_cast<size_t>(Stage::XYToRadius)] = xy_to_radius;
    STAGES[static_cast<size_t>(Stage::XYTo2PtConicalFocalOnCircle)] = xy_to_2pt_conical_focal_on_circle;
    STAGES[static_cast<size_t>(Stage::XYTo2PtConicalWellBehaved)] = xy_to_2pt_conical_well_behaved;
    STAGES[static_cast<size_t>(Stage::XYTo2PtConicalGreater)] = xy_to_2pt_conical_greater;
    STAGES[static_cast<size_t>(Stage::XYTo2PtConicalSmaller)] = xy_to_2pt_conical_smaller;
    STAGES[static_cast<size_t>(Stage::XYTo2PtConicalStrip)] = xy_to_2pt_conical_strip;
    STAGES[static_cast<size_t>(Stage::Mask2PtConicalNan)] = mask_2pt_conical_nan;
    STAGES[static_cast<size_t>(Stage::Mask2PtConicalDegenerates)] = mask_2pt_conical_degenerates;
    STAGES[static_cast<size_t>(Stage::ApplyVectorMask)] = apply_vector_mask;
    STAGES[static_cast<size_t>(Stage::Alter2PtConicalCompensateFocal)] = alter_2pt_conical_compensate_focal;
    STAGES[static_cast<size_t>(Stage::Alter2PtConicalUnswap)] = alter_2pt_conical_unswap;
    STAGES[static_cast<size_t>(Stage::NegateX)] = negate_x;
    STAGES[static_cast<size_t>(Stage::ApplyConcentricScaleBias)] = apply_concentric_scale_bias;
    // Tail variants are selected by builder; map same for now
    stages_init = true;
}

struct StagesInit { StagesInit() { init_stages(); } } stages_init_instance;

} // namespace tiny_skia::pipeline::highp
