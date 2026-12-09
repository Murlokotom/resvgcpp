#include "scan/hairline_aa.hpp"
#include "scan/hairline.hpp"
#include "alpha_runs.hpp"
#include "fixed_point.hpp"
#include "line_clipper.hpp"
#include "math.hpp"
#include "geom.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <optional>
#include <array>
#include <memory>
#include <memory>

namespace tiny_skia::scan::hairline_aa {

struct FixedRect {
    FDot16 left = 0, top = 0, right = 0, bottom = 0;
    static FixedRect from_rect(const Rect& src) {
        return {fdot16::from_f32(src.left()), fdot16::from_f32(src.top()),
                fdot16::from_f32(src.right()), fdot16::from_f32(src.bottom())};
    }
};

static inline uint8_t alpha_mul(AlphaU8 value, int32_t alpha256) {
    int32_t a = (static_cast<int32_t>(value) * alpha256) >> 8;
    assert(a >= 0 && a <= 255);
    return static_cast<uint8_t>(a);
}

static uint8_t i32_to_alpha(int32_t a) { return static_cast<uint8_t>(a & 0xFF); }

static uint32_t compute_anti_width(const AlphaRun* runs) {
    size_t i = 0;
    uint32_t width = 0;
    while (runs[i].has_value()) {
        uint16_t count = *runs[i];
        width += static_cast<uint32_t>(count);
        i += static_cast<size_t>(count);
    }
    return width;
}

static void call_hline_blitter(uint32_t x, std::optional<uint32_t> y, LengthU32 count_len, AlphaU8 alpha, Blitter* blitter) {
    constexpr size_t HLINE_STACK_BUFFER = 100;
    AlphaRun runs[HLINE_STACK_BUFFER + 1];
    AlphaU8 aa[HLINE_STACK_BUFFER];
    for (size_t i = 0; i < HLINE_STACK_BUFFER + 1; ++i) runs[i] = std::nullopt;
    for (size_t i = 0; i < HLINE_STACK_BUFFER; ++i) aa[i] = 0;

    uint32_t count = count_len.get();
    for (;;) {
        aa[0] = alpha;
        uint32_t n = count;
        if (n > static_cast<uint32_t>(HLINE_STACK_BUFFER)) n = static_cast<uint32_t>(HLINE_STACK_BUFFER);
        assert(n <= 0xFFFFu);
        runs[0] = static_cast<uint16_t>(n);
        runs[n] = std::nullopt;
        if (y) blitter->blit_anti_h(x, *y, aa, runs);
        x += n;
        if (n >= count || count == 0) break;
        count -= n;
    }
}

static void do_scanline(FDot8 l, int32_t top_i, FDot8 r, AlphaU8 alpha, Blitter* blitter) {
    assert(l < r);
    auto one_len = LENGTH_U32_ONE;
    if (top_i < 0) return;
    uint32_t top = static_cast<uint32_t>(top_i);

    if ((l >> 8) == ((r - 1) >> 8)) {
        uint32_t left = static_cast<uint32_t>(l >> 8);
        blitter->blit_v(left, top, one_len, alpha_mul(alpha, r - l));
        return;
    }

    uint32_t left = static_cast<uint32_t>(l >> 8);
    if (l & 0xFF) {
        blitter->blit_v(left, top, one_len, alpha_mul(alpha, 256 - (l & 0xFF)));
        left += 1;
    }

    uint32_t right = static_cast<uint32_t>(r >> 8);
    int32_t width_i = static_cast<int32_t>(right) - static_cast<int32_t>(left);
    if (width_i > 0) {
        if (auto width = LengthU32::new_(static_cast<uint32_t>(width_i))) {
            call_hline_blitter(left, top, *width, alpha, blitter);
        }
    }

    if (r & 0xFF) {
        blitter->blit_v(right, top, one_len, alpha_mul(alpha, r & 0xFF));
    }
}

static void fill_dot8(FDot8 l, FDot8 t, FDot8 r, FDot8 b, bool fill_inner, Blitter* blitter) {
    auto to_alpha = [](int32_t a) -> uint8_t { assert(a >= 0 && a <= 255); return static_cast<uint8_t>(a); };

    if (l >= r || t >= b) return;

    int32_t top = t >> 8;
    if (top == ((b - 1) >> 8)) {
        do_scanline(l, top, r, to_alpha(b - t - 1), blitter);
        return;
    }

    if (t & 0xFF) {
        do_scanline(l, top, r, to_alpha(256 - (t & 0xFF)), blitter);
        top += 1;
    }

    int32_t bottom = b >> 8;
    int32_t height_i = bottom - top;
    if (height_i > 0) {
        if (auto height = LengthU32::new_(static_cast<uint32_t>(height_i))) {
            int32_t left_i = l >> 8;
            if (left_i == ((r - 1) >> 8)) {
                if (left_i >= 0 && top >= 0) {
                    blitter->blit_v(static_cast<uint32_t>(left_i), static_cast<uint32_t>(top), *height, to_alpha(r - l - 1));
                }
            } else {
                if (l & 0xFF) {
                    if (left_i >= 0 && top >= 0) {
                        blitter->blit_v(static_cast<uint32_t>(left_i), static_cast<uint32_t>(top), *height, to_alpha(256 - (l & 0xFF)));
                    }
                    left_i += 1;
                }

                int32_t right_i = r >> 8;
                int32_t width_i = right_i - left_i;
                if (fill_inner) {
                    if (width_i > 0) {
                        if (auto width = LengthU32::new_(static_cast<uint32_t>(width_i))) {
                            if (left_i >= 0 && top >= 0) {
                                auto rect = ScreenIntRect::from_xywh_safe(static_cast<uint32_t>(left_i), static_cast<uint32_t>(top), *width, *height);
                                blitter->blit_rect(rect);
                            }
                        }
                    }
                }

                if (r & 0xFF) {
                    if (right_i >= 0 && top >= 0) {
                        blitter->blit_v(static_cast<uint32_t>(right_i), static_cast<uint32_t>(top), *height, to_alpha(r & 0xFF));
                    }
                }
            }
        }
    }

    if (b & 0xFF) {
        do_scanline(l, bottom, r, to_alpha(b & 0xFF), blitter);
    }
}

static void fill_fixed_rect(const FixedRect& rect, Blitter* blitter) {
    fill_dot8(fdot8::from_fdot16(rect.left), fdot8::from_fdot16(rect.top),
              fdot8::from_fdot16(rect.right), fdot8::from_fdot16(rect.bottom), true, blitter);
}

void fill_rect(const Rect& rect, const ScreenIntRect& clip, Blitter* blitter) {
    auto r = rect.intersect(clip.to_rect());
    if (!r) return;
    auto fr = FixedRect::from_rect(*r);
    fill_fixed_rect(fr, blitter);
}

// --- Anti hairline ---

struct AntiHairBlitter {
    virtual ~AntiHairBlitter() = default;
    virtual FDot16 draw_cap(uint32_t x, FDot16 fy, FDot16 slope, int32_t mod64) = 0;
    virtual FDot16 draw_line(uint32_t x, uint32_t stopx, FDot16 fy, FDot16 slope) = 0;
};

static int32_t bad_int(int32_t x) { return x & -x; }
static int32_t any_bad_ints(int32_t a, int32_t b, int32_t c, int32_t d) {
    return (bad_int(a) | bad_int(b) | bad_int(c) | bad_int(d)) >> ((static_cast<int32_t>(sizeof(int32_t)) << 3) - 1);
}
static int32_t contribution_64(FDot6 ordinate) {
    int32_t result = ((ordinate - 1) & 63) + 1;
    assert(result > 0 && result <= 64);
    return result;
}

struct RectClipBlitter final : Blitter {
    Blitter* blitter = nullptr;
    ScreenIntRect clip;

    void blit_anti_h(uint32_t x, uint32_t y, AlphaU8* antialias, AlphaRun* runs) override {
        auto y_in_rect = [&](uint32_t yy) -> bool { return (yy - clip.y()) < clip.height(); };
        if (!y_in_rect(y) || x >= clip.right()) return;
        uint32_t x0 = x;
        uint32_t x1 = x + compute_anti_width(runs);
        if (x1 <= clip.x()) return;
        assert(x0 < x1);
        if (x0 < clip.x()) {
            uint32_t dx = clip.x() - x0;
            AlphaRuns::break_at(antialias, runs, static_cast<int32_t>(dx), static_cast<size_t>(x1 - x0) + 1);
            antialias = antialias + dx;
            runs = runs + dx;
            x0 = clip.x();
        }
        assert(x0 < x1);
        if (x1 > clip.right()) {
            x1 = clip.right();
            AlphaRuns::break_at(antialias, runs, static_cast<int32_t>(x1 - x0), static_cast<size_t>(x1 - x0) + 1);
            runs[(x1 - x0)] = std::nullopt;
        }
        assert(x0 < x1 && !runs[(x1 - x0)].has_value());
        assert(compute_anti_width(runs) == x1 - x0);
        blitter->blit_anti_h(x0, y, antialias, runs);
    }

    void blit_v(uint32_t x, uint32_t y, LengthU32 height, AlphaU8 alpha) override {
        auto x_in_rect = [&](uint32_t xx) -> bool { return (xx - clip.x()) < clip.width(); };
        if (!x_in_rect(x)) return;
        uint32_t y0 = y;
        uint32_t y1 = y + height.get();
        if (y0 < clip.y()) y0 = clip.y();
        if (y1 > clip.bottom()) y1 = clip.bottom();
        if (y0 < y1) {
            if (auto h = LengthU32::new_(y1 - y0)) blitter->blit_v(x, y0, *h, alpha);
        }
    }

    void blit_anti_h2(uint32_t x, uint32_t y, AlphaU8 alpha0, AlphaU8 alpha1) override {
        AlphaU8 aa[2] = {alpha0, alpha1};
        AlphaRun runs[3] = {static_cast<uint16_t>(1), static_cast<uint16_t>(1), std::nullopt};
        blit_anti_h(x, y, aa, runs);
    }

    void blit_anti_v2(uint32_t x, uint32_t y, AlphaU8 alpha0, AlphaU8 alpha1) override {
        AlphaU8 aa0[1] = {alpha0};
        AlphaRun r0[2] = {static_cast<uint16_t>(1), std::nullopt};
        blit_anti_h(x, y, aa0, r0);
        AlphaU8 aa1[1] = {alpha1};
        AlphaRun r1[2] = {static_cast<uint16_t>(1), std::nullopt};
        blit_anti_h(x, y + 1, aa1, r1);
    }
};


struct HLineAntiHairBlitter final : AntiHairBlitter {
    Blitter* blitter = nullptr;
    explicit HLineAntiHairBlitter(Blitter* b) : blitter(b) {}
    FDot16 draw_cap(uint32_t x, FDot16 fy, FDot16, int32_t mod64) override {
        fy += fdot16::HALF; fy = std::max(0, fy);
        uint32_t y = static_cast<uint32_t>(fy >> 16);
        uint8_t a = i32_to_alpha(fy >> 8);
        uint8_t ma = fdot6::small_scale(a, mod64);
        if (ma != 0) call_hline_blitter(x, y, LENGTH_U32_ONE, ma, blitter);
        ma = fdot6::small_scale(static_cast<uint8_t>(255 - a), mod64);
        if (ma != 0) call_hline_blitter(x, (y > 0 ? std::optional<uint32_t>(y - 1) : std::nullopt), LENGTH_U32_ONE, ma, blitter);
        return fy - fdot16::HALF;
    }
    FDot16 draw_line(uint32_t x, uint32_t stop_x, FDot16 fy, FDot16) override {
        auto count = LengthU32::new_(stop_x - x);
        if (!count) return fy;
        fy += fdot16::HALF; fy = std::max(0, fy);
        uint32_t y = static_cast<uint32_t>(fy >> 16);
        uint8_t a = i32_to_alpha(fy >> 8);
        if (a != 0) call_hline_blitter(x, y, *count, a, blitter);
        a = static_cast<uint8_t>(255 - a);
        if (a != 0) call_hline_blitter(x, (y > 0 ? std::optional<uint32_t>(y - 1) : std::nullopt), *count, a, blitter);
        return fy - fdot16::HALF;
    }
};

struct HorishAntiHairBlitter final : AntiHairBlitter {
    Blitter* blitter = nullptr;
    explicit HorishAntiHairBlitter(Blitter* b) : blitter(b) {}
    FDot16 draw_cap(uint32_t x, FDot16 fy, FDot16 dy, int32_t mod64) override {
        fy += fdot16::HALF; fy = std::max(0, fy);
        uint32_t lower_y = static_cast<uint32_t>(fy >> 16);
        uint8_t a = i32_to_alpha(fy >> 8);
        blitter->blit_anti_v2(x, (lower_y > 0 ? lower_y - 1 : 0),
                              fdot6::small_scale(static_cast<uint8_t>(255 - a), mod64),
                              fdot6::small_scale(a, mod64));
        return fy + dy - fdot16::HALF;
    }
    FDot16 draw_line(uint32_t x, uint32_t stop_x, FDot16 fy, FDot16 dy) override {
        assert(x < stop_x); fy += fdot16::HALF;
        for (;;) {
            fy = std::max(0, fy);
            uint32_t lower_y = static_cast<uint32_t>(fy >> 16);
            uint8_t a = i32_to_alpha(fy >> 8);
            blitter->blit_anti_v2(x, (lower_y > 0 ? lower_y - 1 : 0), static_cast<uint8_t>(255 - a), a);
            fy += dy; x += 1; if (x >= stop_x) break;
        }
        return fy - fdot16::HALF;
    }
};

struct VLineAntiHairBlitter final : AntiHairBlitter {
    Blitter* blitter = nullptr;
    explicit VLineAntiHairBlitter(Blitter* b) : blitter(b) {}
    FDot16 draw_cap(uint32_t y, FDot16 fx, FDot16 dx, int32_t mod64) override {
        // Rust `VLineAntiHairBlitter::draw_cap` has no `dx` argument; this
        // parameter only keeps the virtual signature uniform across blitters.
        (void)dx;
        assert(dx == 0); fx += fdot16::HALF; fx = std::max(0, fx);
        uint32_t x = static_cast<uint32_t>(fx >> 16);
        uint8_t a = i32_to_alpha(fx >> 8);
        uint8_t ma = fdot6::small_scale(a, mod64);
        if (ma != 0) blitter->blit_v(x, y, LENGTH_U32_ONE, ma);
        ma = fdot6::small_scale(static_cast<uint8_t>(255 - a), mod64);
        if (ma != 0) blitter->blit_v((x > 0 ? x - 1 : 0), y, LENGTH_U32_ONE, ma);
        return fx - fdot16::HALF;
    }
    FDot16 draw_line(uint32_t y, uint32_t stop_y, FDot16 fx, FDot16 dx) override {
        // As in `draw_cap`, the Rust vertical blitter's `draw_line` takes no `dx`.
        (void)dx;
        assert(dx == 0);
        auto height = LengthU32::new_(stop_y - y);
        if (!height) return fx;
        fx += fdot16::HALF; fx = std::max(0, fx);
        uint32_t x = static_cast<uint32_t>(fx >> 16);
        uint8_t a = i32_to_alpha(fx >> 8);
        if (a != 0) blitter->blit_v(x, y, *height, a);
        a = static_cast<uint8_t>(255 - a);
        if (a != 0) blitter->blit_v((x > 0 ? x - 1 : 0), y, *height, a);
        return fx - fdot16::HALF;
    }
};

struct VertishAntiHairBlitter final : AntiHairBlitter {
    Blitter* blitter = nullptr;
    explicit VertishAntiHairBlitter(Blitter* b) : blitter(b) {}
    FDot16 draw_cap(uint32_t y, FDot16 fx, FDot16 dx, int32_t mod64) override {
        fx += fdot16::HALF; fx = std::max(0, fx);
        uint32_t x = static_cast<uint32_t>(fx >> 16);
        uint8_t a = i32_to_alpha(fx >> 8);
        blitter->blit_anti_h2((x > 0 ? x - 1 : 0), y,
                              fdot6::small_scale(static_cast<uint8_t>(255 - a), mod64),
                              fdot6::small_scale(a, mod64));
        return fx + dx - fdot16::HALF;
    }
    FDot16 draw_line(uint32_t y, uint32_t stop_y, FDot16 fx, FDot16 dx) override {
        assert(y < stop_y); fx += fdot16::HALF;
        for (;;) {
            fx = std::max(0, fx);
            uint32_t x = static_cast<uint32_t>(fx >> 16);
            uint8_t a = i32_to_alpha(fx >> 8);
            blitter->blit_anti_h2((x > 0 ? x - 1 : 0), y, static_cast<uint8_t>(255 - a), a);
            fx += dx; y += 1; if (y >= stop_y) break;
        }
        return fx - fdot16::HALF;
    }
};

static void do_anti_hairline(FDot6 x0, FDot6 y0, FDot6 x1, FDot6 y1,
                             std::optional<ScreenIntRect> clip_opt, Blitter* blitter) {
    if (any_bad_ints(x0, y0, x1, y1) != 0) return;
    assert(fdot6::can_convert_to_fdot16(x0));
    assert(fdot6::can_convert_to_fdot16(y0));
    assert(fdot6::can_convert_to_fdot16(x1));
    assert(fdot6::can_convert_to_fdot16(y1));

    if (std::abs(x1 - x0) > fdot6::from_i32(511) || std::abs(y1 - y0) > fdot6::from_i32(511)) {
        int32_t hx = (x0 >> 1) + (x1 >> 1);
        int32_t hy = (y0 >> 1) + (y1 >> 1);
        do_anti_hairline(x0, y0, hx, hy, clip_opt, blitter);
        do_anti_hairline(hx, hy, x1, y1, clip_opt, blitter);
        return;
    }

    int32_t scale_start = 0, scale_stop = 0, istart = 0, istop = 0;
    FDot16 fstart = 0, slope = 0;
    enum class BlitterKind { HLine, Horish, VLine, Vertish } kind = BlitterKind::HLine;

    if (std::abs(x1 - x0) > std::abs(y1 - y0)) {
        if (x0 > x1) { std::swap(x0, x1); std::swap(y0, y1); }
        istart = fdot6::floor(x0); istop = fdot6::ceil(x1); fstart = fdot6::to_fdot16(y0);
        if (y0 == y1) { slope = 0; kind = BlitterKind::HLine; }
        else { slope = fdot16::fast_div(y1 - y0, x1 - x0); assert(slope >= -fdot16::ONE && slope <= fdot16::ONE); fstart += (slope * (32 - (x0 & 63)) + 32) >> 6; kind = BlitterKind::Horish; }
        assert(istop > istart);
        if (istop - istart == 1) { scale_start = x1 - x0; assert(scale_start >= 0 && scale_start <= 64); scale_stop = 0; }
        else { scale_start = 64 - (x0 & 63); scale_stop = x1 & 63; }
        if (clip_opt) {
            auto clipr = clip_opt->to_int_rect();
            if (istart >= clipr.right() || istop <= clipr.left()) return;
            if (istart < clipr.left()) { fstart += slope * (clipr.left() - istart); istart = clipr.left(); scale_start = 64; if (istop - istart == 1) { scale_start = contribution_64(x1); scale_stop = 0; } }
            if (istop > clipr.right()) { istop = clipr.right(); scale_stop = 0; }
            assert(istart <= istop); if (istart == istop) return;
            int32_t top, bottom;
            if (slope >= 0) { top = fdot16::floor_to_i32(fstart - fdot16::HALF); bottom = fdot16::ceil_to_i32(fstart + (istop - istart - 1) * slope + fdot16::HALF); }
            else { bottom = fdot16::ceil_to_i32(fstart + fdot16::HALF); top = fdot16::floor_to_i32(fstart + (istop - istart - 1) * slope - fdot16::HALF); }
            top -= 1; bottom += 1;
            if (top >= clipr.bottom() || bottom <= clipr.top()) return;
            if (clipr.top() <= top && clipr.bottom() >= bottom) clip_opt = std::nullopt;
        }
    } else {
        if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
        istart = fdot6::floor(y0); istop = fdot6::ceil(y1); fstart = fdot6::to_fdot16(x0);
        if (x0 == x1) { if (y0 == y1) return; slope = 0; kind = BlitterKind::VLine; }
        else { slope = fdot16::fast_div(x1 - x0, y1 - y0); assert(slope <= fdot16::ONE && slope >= -fdot16::ONE); fstart += (slope * (32 - (y0 & 63)) + 32) >> 6; kind = BlitterKind::Vertish; }
        assert(istop > istart);
        if (istop - istart == 1) { scale_start = y1 - y0; assert(scale_start >= 0 && scale_start <= 64); scale_stop = 0; }
        else { scale_start = 64 - (y0 & 63); scale_stop = y1 & 63; }
        if (clip_opt) {
            auto clipr = clip_opt->to_int_rect();
            if (istart >= clipr.bottom() || istop <= clipr.top()) return;
            if (istart < clipr.top()) { fstart += slope * (clipr.top() - istart); istart = clipr.top(); scale_start = 64; if (istop - istart == 1) { scale_start = contribution_64(y1); scale_stop = 0; } }
            if (istop > clipr.bottom()) { istop = clipr.bottom(); scale_stop = 0; }
            assert(istart <= istop); if (istart == istop) return;
            int32_t left, right;
            if (slope >= 0) { left = fdot16::floor_to_i32(fstart - fdot16::HALF); right = fdot16::ceil_to_i32(fstart + (istop - istart - 1) * slope + fdot16::HALF); }
            else { right = fdot16::ceil_to_i32(fstart + fdot16::HALF); left = fdot16::floor_to_i32(fstart + (istop - istart - 1) * slope - fdot16::HALF); }
            left -= 1; right += 1;
            if (left >= clipr.right() || right <= clipr.left()) return;
            if (clipr.left() <= left && clipr.right() >= right) clip_opt = std::nullopt;
        }
    }

    RectClipBlitter clip_blitter;
    Blitter* real_blitter = blitter;
    if (clip_opt) { clip_blitter.blitter = blitter; clip_blitter.clip = *clip_opt; real_blitter = &clip_blitter; }

    assert(istart >= 0);
    uint32_t uistart = static_cast<uint32_t>(istart);
    uint32_t uistop = static_cast<uint32_t>(istop);
    std::unique_ptr<AntiHairBlitter> hb;
    switch (kind) {
        case BlitterKind::HLine: hb = std::make_unique<HLineAntiHairBlitter>(real_blitter); break;
        case BlitterKind::Horish: hb = std::make_unique<HorishAntiHairBlitter>(real_blitter); break;
        case BlitterKind::VLine: hb = std::make_unique<VLineAntiHairBlitter>(real_blitter); break;
        case BlitterKind::Vertish: hb = std::make_unique<VertishAntiHairBlitter>(real_blitter); break;
    }
    fstart = hb->draw_cap(uistart, fstart, slope, scale_start);
    uistart += 1;
    uint32_t full_spans = uistop - uistart - ((scale_stop > 0) ? 1u : 0u);
    if (full_spans > 0) fstart = hb->draw_line(uistart, uistart + full_spans, fstart, slope);
    if (scale_stop > 0) hb->draw_cap(uistop - 1, fstart, slope, scale_stop);
}

static void anti_hair_line_rgn(const Point* points, size_t count, const ScreenIntRect* clip, Blitter* blitter) {
    const float maxv = 32767.0f;
    auto fixed_bounds = *Rect::from_ltrb(-maxv, -maxv, maxv, maxv);
    std::optional<Rect> clip_bounds;
    if (clip) {
        auto out = clip->to_rect().outset(1.0f, 1.0f);
        if (out) clip_bounds = *out;
    }

    for (size_t i = 0; i + 1 < count; ++i) {
        Point pts[2] = {Point::zero(), Point::zero()};
        Point seg[2] = {points[i], points[i + 1]};
        if (!line_clipper::intersect(seg, fixed_bounds, pts)) continue;
        if (clip_bounds) {
            Point tmp[2] = {pts[0], pts[1]};
            if (!line_clipper::intersect(tmp, *clip_bounds, pts)) continue;
        }
        int32_t x0 = fdot6::from_f32(pts[0].x);
        int32_t y0 = fdot6::from_f32(pts[0].y);
        int32_t x1 = fdot6::from_f32(pts[1].x);
        int32_t y1 = fdot6::from_f32(pts[1].y);

        if (clip) {
            int32_t left = std::min(x0, x1); int32_t top = std::min(y0, y1);
            int32_t right = std::max(x0, x1); int32_t bottom = std::max(y0, y1);
            auto ir = IntRect::from_ltrb(fdot6::floor(left) - 1, fdot6::floor(top) - 1, fdot6::ceil(right) + 1, fdot6::ceil(bottom) + 1);
            if (!ir) return;
            if (!clip->to_int_rect().intersect(*ir)) continue;
            if (!clip->to_int_rect().contains(*ir)) {
                auto sub = clip->to_int_rect().intersect(*ir);
                if (sub) { auto s = IntRect_to_screen_int_rect(*sub); if (s) do_anti_hairline(x0, y0, x1, y1, *s, blitter); }
                continue;
            }
        }
        do_anti_hairline(x0, y0, x1, y1, clip ? std::optional<ScreenIntRect>(*clip) : std::nullopt, blitter);
    }
}

void stroke_path(const Path& path, LineCap line_cap, const ScreenIntRect& clip, Blitter* blitter) {
    hairline::stroke_path_impl(path, line_cap, clip, anti_hair_line_rgn, blitter);
}

} // namespace tiny_skia::scan::hairline_aa


