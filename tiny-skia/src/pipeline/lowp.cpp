#include "pipeline/lowp.hpp"
#include "pipeline/mod.hpp"
#include <algorithm>
#include <cstring>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace tiny_skia::pipeline::lowp {

static void next_stage(Pipeline* p) { auto fn = p->program[p->index++]; fn(p); }

void start(const StageFn* functions, const StageFn* tail_functions, const ScreenIntRect* rect,
           AAMaskCtx aa_mask_ctx, MaskCtx mask_ctx, Context* ctx, SubPixmapMut* pixmap_dst) {
    if (!functions || !rect || !ctx || !pixmap_dst) return;
    Pipeline p{};
    p.pixmap_dst = pixmap_dst;
    p.mask_ctx = mask_ctx;
    p.aa_mask_ctx = aa_mask_ctx;
    p.ctx = ctx;
    for (uint32_t y = rect->y(); y < rect->bottom(); ++y) {
        size_t x = rect->x();
        size_t end = rect->right();
        p.program = functions;
        while (x + STAGE_WIDTH <= end) {
            p.index = 0; p.dx = x; p.dy = y; p.tail = STAGE_WIDTH;
            next_stage(&p);
            x += STAGE_WIDTH;
        }
        if (x != end) {
            p.index = 0; p.program = tail_functions ? tail_functions : functions;
            p.dx = x; p.dy = y; p.tail = end - x;
            next_stage(&p);
        }
    }
}

void just_return(Pipeline*) {}

void null_fn(Pipeline*) {}

void move_source_to_destination(Pipeline* p) {
    p->dr = p->r;
    p->dg = p->g;
    p->db = p->b;
    p->da = p->a;
    next_stage(p);
}

void move_destination_to_source(Pipeline* p) {
    p->r = p->dr;
    p->g = p->dg;
    p->b = p->db;
    p->a = p->da;
    next_stage(p);
}

static void load_8(const uint8_t* data, u16x16* a) {
    std::array<uint16_t, 16> arr;
    for (int i = 0; i < 16; ++i) arr[i] = data[i];
    *a = u16x16(arr);
}

static u16x16 div255(u16x16 v) {
    // Skia uses `vrshrq_n_u16(vrsraq_n_u16(v, v, 8), 8)` here when NEON is available,
    // but it doesn't affect performance much and breaks reproducible result. Ignore it.
    // NOTE: the compiler does not replace the division with a shift.
    return (v + u16x16::splat(255)) >> 8;
}

static u16x16 inv(u16x16 v) {
    return u16x16::splat(255) - v;
}

static u16x16 from_float(float f) {
    return u16x16::splat((uint16_t)(f * 255.0f + 0.5f));
}

static u16x16 lerp(u16x16 from, u16x16 to, u16x16 t) {
    return div255(from * inv(t) + to * t);
}

static void load_8888(const PremultipliedColorU8* data, u16x16* r, u16x16* g, u16x16* b, u16x16* a) {
    // As in highp: read the 64 bytes as two vectors and extract the channels
    // with shifts instead of walking the structs lane by lane.
    std::array<uint16_t, 16> r_arr, g_arr, b_arr, a_arr;
#if defined(__AVX2__)
    const __m256i lo = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data));
    const __m256i hi = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + 8));
    const __m256i mask = _mm256_set1_epi32(0xff);
    const auto channel = [&](int shift, uint16_t* out) {
        const __m256i vlo = shift != 0 ? _mm256_srli_epi32(lo, shift) : lo;
        const __m256i vhi = shift != 0 ? _mm256_srli_epi32(hi, shift) : hi;
        // Each masked lane is 0..255. `_mm_packus_epi32` intersects the two
        // 128-bit halves, which is exactly the pixel order we want, and cannot
        // saturate because the values are already in range.
        const auto narrow8 = [](__m256i v) {
            const __m128i l = _mm256_castsi256_si128(v);
            const __m128i h = _mm256_extracti128_si256(v, 1);
            return _mm_packus_epi32(l, h);
        };
        const __m128i nlo = narrow8(_mm256_and_si256(vlo, mask));
        const __m128i nhi = narrow8(_mm256_and_si256(vhi, mask));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out), _mm256_set_m128i(nhi, nlo));
    };
    channel(0, r_arr.data());
    channel(8, g_arr.data());
    channel(16, b_arr.data());
    channel(24, a_arr.data());
#else
    for (int i = 0; i < 16; ++i) {
        r_arr[i] = data[i].red();
        g_arr[i] = data[i].green();
        b_arr[i] = data[i].blue();
        a_arr[i] = data[i].alpha();
    }
#endif
    *r = u16x16(r_arr);
    *g = u16x16(g_arr);
    *b = u16x16(b_arr);
    *a = u16x16(a_arr);
}

static void load_8888_tail(size_t tail, const PremultipliedColorU8* data, u16x16* r, u16x16* g, u16x16* b, u16x16* a) {
    std::array<PremultipliedColorU8, 16> tmp;
    tmp.fill(PremultipliedColorU8::TRANSPARENT);
    for (size_t i = 0; i < tail; ++i) {
        tmp[i] = data[i];
    }
    load_8888(tmp.data(), r, g, b, a);
}

static void store_8888(const u16x16& r, const u16x16& g, const u16x16& b, const u16x16& a, PremultipliedColorU8* data) {
    auto rv = r.as_slice();
    auto gv = g.as_slice();
    auto bv = b.as_slice();
    auto av = a.as_slice();
    for (int i = 0; i < 16; ++i) {
        data[i] = PremultipliedColorU8::from_rgba_unchecked((uint8_t)rv[i], (uint8_t)gv[i], (uint8_t)bv[i], (uint8_t)av[i]);
    }
}

static void store_8888_tail(const u16x16& r, const u16x16& g, const u16x16& b, const u16x16& a, size_t tail, PremultipliedColorU8* data) {
    auto rv = r.as_slice();
    auto gv = g.as_slice();
    auto bv = b.as_slice();
    auto av = a.as_slice();
    for (int i = 0; i < 16; ++i) {
        data[i] = PremultipliedColorU8::from_rgba_unchecked((uint8_t)rv[i], (uint8_t)gv[i], (uint8_t)bv[i], (uint8_t)av[i]);
        if (i + 1 == (int)tail) break;
    }
}

void premultiply(Pipeline* p) {
    p->r = div255(p->r * p->a);
    p->g = div255(p->g * p->a);
    p->b = div255(p->b * p->a);
    next_stage(p);
}

void uniform_color(Pipeline* p) {
    auto ctx = p->ctx->uniform_color;
    p->r = u16x16::splat(ctx.rgba[0]);
    p->g = u16x16::splat(ctx.rgba[1]);
    p->b = u16x16::splat(ctx.rgba[2]);
    p->a = u16x16::splat(ctx.rgba[3]);
    next_stage(p);
}

void load_dst(Pipeline* p) {
    load_8888(p->pixmap_dst->slice16_at_xy(p->dx, p->dy), &p->dr, &p->dg, &p->db, &p->da);
    next_stage(p);
}

void load_dst_tail(Pipeline* p) {
    load_8888_tail(p->tail, p->pixmap_dst->slice_at_xy(p->dx, p->dy), &p->dr, &p->dg, &p->db, &p->da);
    next_stage(p);
}

void store(Pipeline* p) {
    store_8888(p->r, p->g, p->b, p->a, p->pixmap_dst->slice16_at_xy(p->dx, p->dy));
    next_stage(p);
}

void store_tail(Pipeline* p) {
    store_8888_tail(p->r, p->g, p->b, p->a, p->tail, p->pixmap_dst->slice_at_xy(p->dx, p->dy));
    next_stage(p);
}

void load_dst_u8(Pipeline* p) {
    load_8(p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy), &p->da);
    next_stage(p);
}

void load_dst_u8_tail(Pipeline* p) {
    auto data = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    std::array<uint8_t, 16> tmp;
    tmp.fill(0);
    for (size_t i = 0; i < p->tail; ++i) {
        tmp[i] = data[i];
    }
    load_8(tmp.data(), &p->da);
    next_stage(p);
}

void store_u8(Pipeline* p) {
    auto data = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    auto a = p->a.as_slice();
    for (int i = 0; i < 16; ++i) {
        data[i] = (uint8_t)a[i];
        if (i + 1 == (int)p->tail) break;
    }
    next_stage(p);
}

void store_u8_tail(Pipeline* p) {
    auto data = p->pixmap_dst->slice_mask_at_xy(p->dx, p->dy);
    auto a = p->a.as_slice();
    for (int i = 0; i < 16; ++i) {
        data[i] = (uint8_t)a[i];
        if (i + 1 == (int)p->tail) break;
    }
    next_stage(p);
}

void load_mask_u8(Pipeline* p) {
    size_t offset = p->mask_ctx.offset(p->dx, p->dy);
    u16x16 c{};
    for (size_t i = 0; i < p->tail; ++i) {
        c.v[i] = static_cast<uint16_t>(p->mask_ctx.data[offset + i]);
    }
    p->r = u16x16::splat(0);
    p->g = u16x16::splat(0);
    p->b = u16x16::splat(0);
    p->a = c;
    next_stage(p);
}

void mask_u8(Pipeline* p) {
    size_t offset = p->mask_ctx.offset(p->dx, p->dy);
    u16x16 c{};
    for (size_t i = 0; i < p->tail; ++i) {
        c.v[i] = static_cast<uint16_t>(p->mask_ctx.data[offset + i]);
    }
    if (c == u16x16::splat(0)) {
        return;
    }
    p->r = div255(p->r * c);
    p->g = div255(p->g * c);
    p->b = div255(p->b * c);
    p->a = div255(p->a * c);
    next_stage(p);
}

void scale_u8(Pipeline* p) {
    auto data = p->aa_mask_ctx.copy_at_xy(p->dx, p->dy, p->tail);
    std::array<uint16_t, 16> arr{};
    arr[0] = data[0];
    arr[1] = data[1];
    u16x16 c(arr);
    p->r = div255(p->r * c);
    p->g = div255(p->g * c);
    p->b = div255(p->b * c);
    p->a = div255(p->a * c);
    next_stage(p);
}

void lerp_u8(Pipeline* p) {
    auto data = p->aa_mask_ctx.copy_at_xy(p->dx, p->dy, p->tail);
    std::array<uint16_t, 16> arr{};
    arr[0] = data[0];
    arr[1] = data[1];
    u16x16 c(arr);
    p->r = lerp(p->dr, p->r, c);
    p->g = lerp(p->dg, p->g, c);
    p->b = lerp(p->db, p->b, c);
    p->a = lerp(p->da, p->a, c);
    next_stage(p);
}

void scale_1_float(Pipeline* p) {
    u16x16 c = from_float(p->ctx->current_coverage);
    p->r = div255(p->r * c);
    p->g = div255(p->g * c);
    p->b = div255(p->b * c);
    p->a = div255(p->a * c);
    next_stage(p);
}

void lerp_1_float(Pipeline* p) {
    u16x16 c = from_float(p->ctx->current_coverage);
    p->r = lerp(p->dr, p->r, c);
    p->g = lerp(p->dg, p->g, c);
    p->b = lerp(p->db, p->b, c);
    p->a = lerp(p->da, p->a, c);
    next_stage(p);
}

static inline void split(const wide::f32x16& v, u16x16* lo, u16x16* hi) {
    // We're splitting f32x16 (512bit) into two u16x16 (256 bit).
    uint8_t data[64];
    uint8_t* d0 = reinterpret_cast<uint8_t*>(lo->v.data());
    uint8_t* d1 = reinterpret_cast<uint8_t*>(hi->v.data());
    std::memcpy(data, &v, 64);
    std::memcpy(d0, data, 32);
    std::memcpy(d1, data + 32, 32);
}

static inline wide::f32x16 join(const u16x16& lo, const u16x16& hi) {
    // We're joining two u16x16 (256 bit) into f32x16 (512bit).
    uint8_t d0[32];
    uint8_t d1[32];
    std::memcpy(d0, lo.v.data(), 32);
    std::memcpy(d1, hi.v.data(), 32);
    wide::f32x16 v;
    uint8_t* data = reinterpret_cast<uint8_t*>(&v);
    std::memcpy(data, d0, 32);
    std::memcpy(data + 32, d1, 32);
    return v;
}

static inline wide::f32x16 mad(wide::f32x16 f, wide::f32x16 m, wide::f32x16 a) {
    // NEON vmlaq_f32 doesn't seem to affect performance in any way. Ignore it.
    return f * m + a;
}

static inline void round_f32_to_u16(
    wide::f32x16 rf, wide::f32x16 gf, wide::f32x16 bf, wide::f32x16 af,
    u16x16* r, u16x16* g, u16x16* b, u16x16* a
) {
    // TODO: may produce a slightly different result to Skia
    //       affects the two_stops_linear_mirror test
    rf = rf.normalize() * wide::f32x16::splat(255.0f) + wide::f32x16::splat(0.5f);
    gf = gf.normalize() * wide::f32x16::splat(255.0f) + wide::f32x16::splat(0.5f);
    bf = bf.normalize() * wide::f32x16::splat(255.0f) + wide::f32x16::splat(0.5f);
    af = af * wide::f32x16::splat(255.0f) + wide::f32x16::splat(0.5f);

    rf.save_to_u16x16(r);
    gf.save_to_u16x16(g);
    bf.save_to_u16x16(b);
    af.save_to_u16x16(a);
}

static void gradient_lookup(
    const GradientCtx& ctx, const u16x16& idx, wide::f32x16 t,
    u16x16* r, u16x16* g, u16x16* b, u16x16* a
) {
    auto gather = [&](auto comp) -> wide::f32x16 {
        return wide::f32x16(
            wide::f32x8(
                wide::f32x4({comp(ctx.factors[idx.v[0]]), comp(ctx.factors[idx.v[1]]), comp(ctx.factors[idx.v[2]]), comp(ctx.factors[idx.v[3]])}),
                wide::f32x4({comp(ctx.factors[idx.v[4]]), comp(ctx.factors[idx.v[5]]), comp(ctx.factors[idx.v[6]]), comp(ctx.factors[idx.v[7]])})
            ),
            wide::f32x8(
                wide::f32x4({comp(ctx.factors[idx.v[ 8]]), comp(ctx.factors[idx.v[ 9]]), comp(ctx.factors[idx.v[10]]), comp(ctx.factors[idx.v[11]])}),
                wide::f32x4({comp(ctx.factors[idx.v[12]]), comp(ctx.factors[idx.v[13]]), comp(ctx.factors[idx.v[14]]), comp(ctx.factors[idx.v[15]])})
            )
        );
    };
    auto gather_bias = [&](auto comp) -> wide::f32x16 {
        return wide::f32x16(
            wide::f32x8(
                wide::f32x4({comp(ctx.biases[idx.v[0]]), comp(ctx.biases[idx.v[1]]), comp(ctx.biases[idx.v[2]]), comp(ctx.biases[idx.v[3]])}),
                wide::f32x4({comp(ctx.biases[idx.v[4]]), comp(ctx.biases[idx.v[5]]), comp(ctx.biases[idx.v[6]]), comp(ctx.biases[idx.v[7]])})
            ),
            wide::f32x8(
                wide::f32x4({comp(ctx.biases[idx.v[ 8]]), comp(ctx.biases[idx.v[ 9]]), comp(ctx.biases[idx.v[10]]), comp(ctx.biases[idx.v[11]])}),
                wide::f32x4({comp(ctx.biases[idx.v[12]]), comp(ctx.biases[idx.v[13]]), comp(ctx.biases[idx.v[14]]), comp(ctx.biases[idx.v[15]])})
            )
        );
    };

    auto fr = gather([](const GradientColor& c){ return c.r; });
    auto fg = gather([](const GradientColor& c){ return c.g; });
    auto fb = gather([](const GradientColor& c){ return c.b; });
    auto fa = gather([](const GradientColor& c){ return c.a; });

    auto br = gather_bias([](const GradientColor& c){ return c.r; });
    auto bg = gather_bias([](const GradientColor& c){ return c.g; });
    auto bb = gather_bias([](const GradientColor& c){ return c.b; });
    auto ba = gather_bias([](const GradientColor& c){ return c.a; });

    round_f32_to_u16(
        mad(t, fr, br),
        mad(t, fg, bg),
        mad(t, fb, bb),
        mad(t, fa, ba),
        r, g, b, a
    );
}

void seed_shader(Pipeline* p) {
    // iota = [0.5, 1.5, ..., 15.5]
    wide::f32x16 iota(
        wide::f32x8(wide::f32x4({0.5f, 1.5f, 2.5f, 3.5f}), wide::f32x4({4.5f, 5.5f, 6.5f, 7.5f})),
        wide::f32x8(wide::f32x4({8.5f, 9.5f, 10.5f, 11.5f}), wide::f32x4({12.5f, 13.5f, 14.5f, 15.5f}))
    );

    wide::f32x16 x = wide::f32x16::splat((float)p->dx) + iota;
    wide::f32x16 y = wide::f32x16::splat((float)p->dy + 0.5f);
    split(x, &p->r, &p->g);
    split(y, &p->b, &p->a);

    next_stage(p);
}

void transform(Pipeline* p) {
    const auto& ts = p->ctx->transform;

    wide::f32x16 x = join(p->r, p->g);
    wide::f32x16 y = join(p->b, p->a);

    wide::f32x16 nx = mad(x, wide::f32x16::splat(ts.sx), mad(y, wide::f32x16::splat(ts.kx), wide::f32x16::splat(ts.tx)));
    wide::f32x16 ny = mad(x, wide::f32x16::splat(ts.ky), mad(y, wide::f32x16::splat(ts.sy), wide::f32x16::splat(ts.ty)));

    split(nx, &p->r, &p->g);
    split(ny, &p->b, &p->a);

    next_stage(p);
}

void pad_x1(Pipeline* p) {
    wide::f32x16 x = join(p->r, p->g);
    x = x.normalize();
    split(x, &p->r, &p->g);

    next_stage(p);
}

void reflect_x1(Pipeline* p) {
    wide::f32x16 x = join(p->r, p->g);
    auto two = [](wide::f32x16 v) { return v + v; };
    x = (
        (x - wide::f32x16::splat(1.0f))
        - two(((x - wide::f32x16::splat(1.0f)) * wide::f32x16::splat(0.5f)).floor())
        - wide::f32x16::splat(1.0f)
    ).abs().normalize();
    split(x, &p->r, &p->g);

    next_stage(p);
}

void repeat_x1(Pipeline* p) {
    wide::f32x16 x = join(p->r, p->g);
    x = (x - x.floor()).normalize();
    split(x, &p->r, &p->g);

    next_stage(p);
}

void gradient(Pipeline* p) {
    const auto& ctx = p->ctx->gradient;

    // N.B. The loop starts at 1 because idx 0 is the color to use before the first stop.
    wide::f32x16 t = join(p->r, p->g);
    u16x16 idx = u16x16::splat(0);
    for (size_t i = 1; i < ctx.len; ++i) {
        float tt = ctx.t_values[i].get();
        // Compare t against tt: t components are f32x16 (lo/hi f32x8, each f32x4).
        // We need to extract 16 floats from t.
        float tvals[16];
        std::memcpy(tvals, &t, 64);
        for (int j = 0; j < 16; ++j) {
            idx.v[j] += (tvals[j] >= tt) ? 1 : 0;
        }
    }
    gradient_lookup(ctx, idx, t, &p->r, &p->g, &p->b, &p->a);

    next_stage(p);
}

void evenly_spaced_2_stop_gradient(Pipeline* p) {
    const auto& ctx = p->ctx->evenly_spaced_2_stop_gradient;

    wide::f32x16 t = join(p->r, p->g);
    round_f32_to_u16(
        mad(t, wide::f32x16::splat(ctx.factor.r), wide::f32x16::splat(ctx.bias.r)),
        mad(t, wide::f32x16::splat(ctx.factor.g), wide::f32x16::splat(ctx.bias.g)),
        mad(t, wide::f32x16::splat(ctx.factor.b), wide::f32x16::splat(ctx.bias.b)),
        mad(t, wide::f32x16::splat(ctx.factor.a), wide::f32x16::splat(ctx.bias.a)),
        &p->r, &p->g, &p->b, &p->a
    );

    next_stage(p);
}

void xy_to_radius(Pipeline* p) {
    wide::f32x16 x = join(p->r, p->g);
    wide::f32x16 y = join(p->b, p->a);
    x = (x * x + y * y).sqrt();
    split(x, &p->r, &p->g);
    split(y, &p->b, &p->a);

    next_stage(p);
}

void source_over_rgba(Pipeline* p) {
    load_8888(p->pixmap_dst->slice16_at_xy(p->dx, p->dy), &p->dr, &p->dg, &p->db, &p->da);
    p->r = p->r + div255(p->dr * inv(p->a));
    p->g = p->g + div255(p->dg * inv(p->a));
    p->b = p->b + div255(p->db * inv(p->a));
    p->a = p->a + div255(p->da * inv(p->a));
    store_8888(p->r, p->g, p->b, p->a, p->pixmap_dst->slice16_at_xy(p->dx, p->dy));
    next_stage(p);
}

void source_over_rgba_tail(Pipeline* p) {
    load_8888_tail(p->tail, p->pixmap_dst->slice_at_xy(p->dx, p->dy), &p->dr, &p->dg, &p->db, &p->da);
    p->r = p->r + div255(p->dr * inv(p->a));
    p->g = p->g + div255(p->dg * inv(p->a));
    p->b = p->b + div255(p->db * inv(p->a));
    p->a = p->a + div255(p->da * inv(p->a));
    store_8888_tail(p->r, p->g, p->b, p->a, p->tail, p->pixmap_dst->slice_at_xy(p->dx, p->dy));
    next_stage(p);
}

static void blend_clear(Pipeline* p) {
    p->r = u16x16::splat(0);
    p->g = u16x16::splat(0);
    p->b = u16x16::splat(0);
    p->a = u16x16::splat(0);
    next_stage(p);
}

static void blend_source_atop(Pipeline* p) {
    p->r = div255(p->r * p->da + p->dr * inv(p->a));
    p->g = div255(p->g * p->da + p->dg * inv(p->a));
    p->b = div255(p->b * p->da + p->db * inv(p->a));
    p->a = div255(p->a * p->da + p->da * inv(p->a));
    next_stage(p);
}

static void blend_destination_atop(Pipeline* p) {
    p->r = div255(p->dr * p->a + p->r * inv(p->da));
    p->g = div255(p->dg * p->a + p->g * inv(p->da));
    p->b = div255(p->db * p->a + p->b * inv(p->da));
    p->a = div255(p->da * p->a + p->a * inv(p->da));
    next_stage(p);
}

static void blend_source_in(Pipeline* p) {
    p->r = div255(p->r * p->da);
    p->g = div255(p->g * p->da);
    p->b = div255(p->b * p->da);
    p->a = div255(p->a * p->da);
    next_stage(p);
}

static void blend_destination_in(Pipeline* p) {
    p->r = div255(p->dr * p->a);
    p->g = div255(p->dg * p->a);
    p->b = div255(p->db * p->a);
    p->a = div255(p->da * p->a);
    next_stage(p);
}

static void blend_source_out(Pipeline* p) {
    p->r = div255(p->r * inv(p->da));
    p->g = div255(p->g * inv(p->da));
    p->b = div255(p->b * inv(p->da));
    p->a = div255(p->a * inv(p->da));
    next_stage(p);
}

static void blend_destination_out(Pipeline* p) {
    p->r = div255(p->dr * inv(p->a));
    p->g = div255(p->dg * inv(p->a));
    p->b = div255(p->db * inv(p->a));
    p->a = div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_source_over(Pipeline* p) {
    p->r = p->r + div255(p->dr * inv(p->a));
    p->g = p->g + div255(p->dg * inv(p->a));
    p->b = p->b + div255(p->db * inv(p->a));
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_destination_over(Pipeline* p) {
    p->r = p->dr + div255(p->r * inv(p->da));
    p->g = p->dg + div255(p->g * inv(p->da));
    p->b = p->db + div255(p->b * inv(p->da));
    p->a = p->da + div255(p->a * inv(p->da));
    next_stage(p);
}

static void blend_modulate(Pipeline* p) {
    p->r = div255(p->r * p->dr);
    p->g = div255(p->g * p->dg);
    p->b = div255(p->b * p->db);
    p->a = div255(p->a * p->da);
    next_stage(p);
}

static void blend_multiply(Pipeline* p) {
    p->r = div255(p->r * inv(p->da) + p->dr * inv(p->a) + p->r * p->dr);
    p->g = div255(p->g * inv(p->da) + p->dg * inv(p->a) + p->g * p->dg);
    p->b = div255(p->b * inv(p->da) + p->db * inv(p->a) + p->b * p->db);
    p->a = div255(p->a * inv(p->da) + p->da * inv(p->a) + p->a * p->da);
    next_stage(p);
}

static void blend_screen(Pipeline* p) {
    p->r = p->r + p->dr - div255(p->r * p->dr);
    p->g = p->g + p->dg - div255(p->g * p->dg);
    p->b = p->b + p->db - div255(p->b * p->db);
    p->a = p->a + p->da - div255(p->a * p->da);
    next_stage(p);
}

static void blend_xor(Pipeline* p) {
    p->r = div255(p->r * inv(p->da) + p->dr * inv(p->a));
    p->g = div255(p->g * inv(p->da) + p->dg * inv(p->a));
    p->b = div255(p->b * inv(p->da) + p->db * inv(p->a));
    p->a = div255(p->a * inv(p->da) + p->da * inv(p->a));
    next_stage(p);
}

static void blend_plus(Pipeline* p) {
    p->r = (p->r + p->dr).min(u16x16::splat(255));
    p->g = (p->g + p->dg).min(u16x16::splat(255));
    p->b = (p->b + p->db).min(u16x16::splat(255));
    p->a = (p->a + p->da).min(u16x16::splat(255));
    next_stage(p);
}

static void blend_darken(Pipeline* p) {
    p->r = p->r + p->dr - div255((p->r * p->da).max(p->dr * p->a));
    p->g = p->g + p->dg - div255((p->g * p->da).max(p->dg * p->a));
    p->b = p->b + p->db - div255((p->b * p->da).max(p->db * p->a));
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_lighten(Pipeline* p) {
    p->r = p->r + p->dr - div255((p->r * p->da).min(p->dr * p->a));
    p->g = p->g + p->dg - div255((p->g * p->da).min(p->dg * p->a));
    p->b = p->b + p->db - div255((p->b * p->da).min(p->db * p->a));
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_exclusion(Pipeline* p) {
    p->r = p->r + p->dr - u16x16::splat(2) * div255(p->r * p->dr);
    p->g = p->g + p->dg - u16x16::splat(2) * div255(p->g * p->dg);
    p->b = p->b + p->db - u16x16::splat(2) * div255(p->b * p->db);
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_difference(Pipeline* p) {
    p->r = p->r + p->dr - u16x16::splat(2) * div255((p->r * p->da).min(p->dr * p->a));
    p->g = p->g + p->dg - u16x16::splat(2) * div255((p->g * p->da).min(p->dg * p->a));
    p->b = p->b + p->db - u16x16::splat(2) * div255((p->b * p->da).min(p->db * p->a));
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_hard_light(Pipeline* p) {
    p->r = div255(p->r * inv(p->da) + p->dr * inv(p->a) + (p->r + p->r).cmp_le(p->a).blend(u16x16::splat(2) * p->r * p->dr, p->a * p->da - u16x16::splat(2) * (p->a - p->r) * (p->da - p->dr)));
    p->g = div255(p->g * inv(p->da) + p->dg * inv(p->a) + (p->g + p->g).cmp_le(p->a).blend(u16x16::splat(2) * p->g * p->dg, p->a * p->da - u16x16::splat(2) * (p->a - p->g) * (p->da - p->dg)));
    p->b = div255(p->b * inv(p->da) + p->db * inv(p->a) + (p->b + p->b).cmp_le(p->a).blend(u16x16::splat(2) * p->b * p->db, p->a * p->da - u16x16::splat(2) * (p->a - p->b) * (p->da - p->db)));
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

static void blend_overlay(Pipeline* p) {
    p->r = div255(p->r * inv(p->da) + p->dr * inv(p->a) + (p->dr + p->dr).cmp_le(p->da).blend(u16x16::splat(2) * p->r * p->dr, p->a * p->da - u16x16::splat(2) * (p->a - p->r) * (p->da - p->dr)));
    p->g = div255(p->g * inv(p->da) + p->dg * inv(p->a) + (p->dg + p->dg).cmp_le(p->da).blend(u16x16::splat(2) * p->g * p->dg, p->a * p->da - u16x16::splat(2) * (p->a - p->g) * (p->da - p->dg)));
    p->b = div255(p->b * inv(p->da) + p->db * inv(p->a) + (p->db + p->db).cmp_le(p->da).blend(u16x16::splat(2) * p->b * p->db, p->a * p->da - u16x16::splat(2) * (p->a - p->b) * (p->da - p->db)));
    p->a = p->a + div255(p->da * inv(p->a));
    next_stage(p);
}

StageFn STAGES[STAGES_COUNT] = {};

static bool stages_init = false;

static void init_stages() {
    if (stages_init) return;
    for (size_t i = 0; i < STAGES_COUNT; ++i) STAGES[i] = null_fn;
    STAGES[static_cast<size_t>(Stage::MoveSourceToDestination)] = move_source_to_destination;
    STAGES[static_cast<size_t>(Stage::MoveDestinationToSource)] = move_destination_to_source;
    STAGES[static_cast<size_t>(Stage::Premultiply)] = premultiply;
    STAGES[static_cast<size_t>(Stage::UniformColor)] = uniform_color;
    STAGES[static_cast<size_t>(Stage::SeedShader)] = seed_shader;
    STAGES[static_cast<size_t>(Stage::LoadDestination)] = load_dst;
    STAGES[static_cast<size_t>(Stage::Store)] = store;
    STAGES[static_cast<size_t>(Stage::LoadDestinationU8)] = load_dst_u8;
    STAGES[static_cast<size_t>(Stage::StoreU8)] = store_u8;
    STAGES[static_cast<size_t>(Stage::LoadMaskU8)] = load_mask_u8;
    STAGES[static_cast<size_t>(Stage::MaskU8)] = mask_u8;
    STAGES[static_cast<size_t>(Stage::ScaleU8)] = scale_u8;
    STAGES[static_cast<size_t>(Stage::LerpU8)] = lerp_u8;
    STAGES[static_cast<size_t>(Stage::Scale1Float)] = scale_1_float;
    STAGES[static_cast<size_t>(Stage::Lerp1Float)] = lerp_1_float;
    STAGES[static_cast<size_t>(Stage::DestinationAtop)] = blend_destination_atop;
    STAGES[static_cast<size_t>(Stage::DestinationIn)] = blend_destination_in;
    STAGES[static_cast<size_t>(Stage::DestinationOut)] = blend_destination_out;
    STAGES[static_cast<size_t>(Stage::DestinationOver)] = blend_destination_over;
    STAGES[static_cast<size_t>(Stage::SourceAtop)] = blend_source_atop;
    STAGES[static_cast<size_t>(Stage::SourceIn)] = blend_source_in;
    STAGES[static_cast<size_t>(Stage::SourceOut)] = blend_source_out;
    STAGES[static_cast<size_t>(Stage::SourceOver)] = blend_source_over;
    STAGES[static_cast<size_t>(Stage::Clear)] = blend_clear;
    STAGES[static_cast<size_t>(Stage::Modulate)] = blend_modulate;
    STAGES[static_cast<size_t>(Stage::Multiply)] = blend_multiply;
    STAGES[static_cast<size_t>(Stage::Plus)] = blend_plus;
    STAGES[static_cast<size_t>(Stage::Screen)] = blend_screen;
    STAGES[static_cast<size_t>(Stage::Xor)] = blend_xor;
    STAGES[static_cast<size_t>(Stage::Darken)] = blend_darken;
    STAGES[static_cast<size_t>(Stage::Lighten)] = blend_lighten;
    STAGES[static_cast<size_t>(Stage::Exclusion)] = blend_exclusion;
    STAGES[static_cast<size_t>(Stage::Difference)] = blend_difference;
    STAGES[static_cast<size_t>(Stage::HardLight)] = blend_hard_light;
    STAGES[static_cast<size_t>(Stage::Overlay)] = blend_overlay;
    STAGES[static_cast<size_t>(Stage::SourceOverRgba)] = source_over_rgba;
    STAGES[static_cast<size_t>(Stage::Transform)] = transform;
    STAGES[static_cast<size_t>(Stage::PadX1)] = pad_x1;
    STAGES[static_cast<size_t>(Stage::ReflectX1)] = reflect_x1;
    STAGES[static_cast<size_t>(Stage::RepeatX1)] = repeat_x1;
    STAGES[static_cast<size_t>(Stage::Gradient)] = gradient;
    STAGES[static_cast<size_t>(Stage::EvenlySpaced2StopGradient)] = evenly_spaced_2_stop_gradient;
    STAGES[static_cast<size_t>(Stage::XYToRadius)] = xy_to_radius;
    stages_init = true;
}

struct StagesInit { StagesInit() { init_stages(); } } stages_init_instance;

} // namespace tiny_skia::pipeline::lowp

