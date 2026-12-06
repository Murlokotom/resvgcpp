#include "scan/path_aa.hpp"
#include "scan/path.hpp"
#include "alpha_runs.hpp"
#include "math.hpp"
#include "geom.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <optional>

namespace tiny_skia::scan::path_aa {

static constexpr uint32_t SUPERSAMPLE_SHIFT = 2;
static constexpr uint32_t SHIFT = SUPERSAMPLE_SHIFT;
static constexpr uint32_t SCALE = 1u << SHIFT;
static constexpr uint32_t MASK = SCALE - 1;

static int32_t overflows_short_shift(int32_t value, int32_t shift) {
    int32_t s = 16 + shift;
    return (left_shift(value, s) >> s) - value;
}

static int32_t rect_overflows_short_shift(const IntRect& rect, int32_t shift) {
    assert(overflows_short_shift(8191, shift) == 0);
    assert(overflows_short_shift(8192, shift) != 0);
    assert(overflows_short_shift(32767, 0) == 0);
    assert(overflows_short_shift(32768, 0) != 0);
    return overflows_short_shift(rect.left(), shift)
         | overflows_short_shift(rect.top(), shift)
         | overflows_short_shift(rect.right(), shift)
         | overflows_short_shift(rect.bottom(), shift);
}

static AlphaU8 coverage_to_partial_alpha(uint32_t aa) {
    aa <<= (8 - 2 * SHIFT);
    return static_cast<AlphaU8>(aa);
}

struct BaseSuperBlitter {
    Blitter* real_blitter = nullptr;
    int32_t curr_iy = 0;
    LengthU32 width = *LengthU32::new_(1);
    uint32_t left = 0;
    uint32_t super_left = 0;
    int32_t curr_y = 0;
    int32_t top = 0;

    static std::optional<BaseSuperBlitter> new_(const IntRect& bounds, const ScreenIntRect& clip_rect, Blitter* blitter) {
        auto sect_i = bounds.intersect(clip_rect.to_int_rect());
        if (!sect_i) return std::nullopt;
        auto sect = IntRect_to_screen_int_rect(*sect_i);
        if (!sect) return std::nullopt;
        BaseSuperBlitter b;
        b.real_blitter = blitter;
        b.curr_iy = static_cast<int32_t>(sect->y()) - 1;
        b.width = sect->width_safe();
        b.left = sect->x();
        b.super_left = sect->x() << SHIFT;
        b.curr_y = (static_cast<int32_t>(sect->y()) << SHIFT) - 1;
        b.top = static_cast<int32_t>(sect->y());
        return b;
    }
};

struct SuperBlitter : Blitter {
    BaseSuperBlitter base{};
    AlphaRuns runs = AlphaRuns::new_(*LengthU32::new_(1));
    size_t offset_x = 0;

    static std::optional<SuperBlitter> new_(const IntRect& bounds, const ScreenIntRect& clip_rect, Blitter* blitter) {
        auto base = BaseSuperBlitter::new_(bounds, clip_rect, blitter);
        if (!base) return std::nullopt;
        SuperBlitter s;
        s.base = *base;
        s.runs = AlphaRuns::new_(s.base.width);
        s.offset_x = 0;
        return s;
    }

    void flush() {
        if (base.curr_iy >= base.top) {
            if (!runs.is_empty()) {
                base.real_blitter->blit_anti_h(base.left, static_cast<uint32_t>(base.curr_iy),
                                                runs.alpha.data(), runs.runs.data());
                runs.reset(base.width);
                offset_x = 0;
            }
            base.curr_iy = base.top - 1;
        }
    }

    ~SuperBlitter() override { flush(); }

    void blit_h(uint32_t x, uint32_t y, LengthU32 width) override {
        int32_t iy = static_cast<int32_t>(y >> SHIFT);
        assert(iy >= base.curr_iy);

        uint32_t w = width.get();
        if (x >= base.super_left) {
            x = x - base.super_left;
        } else {
            w = x + w;
            x = 0;
        }

        uint32_t super_right = base.width.get() << SHIFT;
        if (x + w > super_right) {
            if (x >= super_right) return;
            w = super_right - x;
        }

        assert(static_cast<int32_t>(y) >= base.curr_y);
        if (base.curr_y != static_cast<int32_t>(y)) {
            offset_x = 0;
            base.curr_y = static_cast<int32_t>(y);
        }

        if (iy != base.curr_iy) {
            flush();
            base.curr_iy = iy;
        }

        uint32_t start = x;
        uint32_t stop = x + w;

        assert(stop > start);
        uint32_t fb = start & MASK;
        uint32_t fe = stop & MASK;
        int32_t n = static_cast<int32_t>(stop >> SHIFT) - static_cast<int32_t>(start >> SHIFT) - 1;

        if (n < 0) {
            fb = fe - fb;
            n = 0;
            fe = 0;
        } else {
            if (fb == 0) {
                n += 1;
            } else {
                fb = SCALE - fb;
            }
        }

        uint8_t max_value = static_cast<uint8_t>((1u << (8 - SHIFT)) - (((y & MASK) + 1) >> SHIFT));
        offset_x = runs.add(start >> SHIFT,
                            coverage_to_partial_alpha(fb),
                            static_cast<size_t>(n),
                            coverage_to_partial_alpha(fe),
                            max_value,
                            offset_x);
    }
};

static void fill_path_impl(const Path& path, FillRule fill_rule, const IntRect& bounds,
                           const ScreenIntRect& clip, Blitter* blitter) {
    auto sb = SuperBlitter::new_(bounds, clip, blitter);
    if (!sb) return;

    bool path_contained_in_clip = false;
    if (auto b = IntRect_to_screen_int_rect(bounds)) {
        path_contained_in_clip = clip.contains(*b);
    } else {
        path_contained_in_clip = false;
    }

    scan::path::fill_path_impl(path, fill_rule, clip, bounds.top(), bounds.bottom(),
                               static_cast<int32_t>(SHIFT), path_contained_in_clip, &*sb);
}

void fill_path(const Path& path, FillRule fill_rule, const ScreenIntRect& clip, Blitter* blitter) {
    auto ir_opt = Rect::from_ltrb(
        std::floor(path.bounds().left()),
        std::floor(path.bounds().top()),
        std::ceil(path.bounds().right()),
        std::ceil(path.bounds().bottom()));
    if (!ir_opt) return;
    auto ir = ir_opt->round_out();
    if (!ir) return;

    auto clipped_ir = ir->intersect(clip.to_int_rect());
    if (!clipped_ir) return;
    if (rect_overflows_short_shift(*clipped_ir, static_cast<int32_t>(SHIFT)) != 0) {
        scan::path::fill_path(path, fill_rule, clip, blitter);
        return;
    }

    {
        const uint32_t MAX_CLIP_COORD = 32767;
        if (clip.right() > MAX_CLIP_COORD || clip.bottom() > MAX_CLIP_COORD) return;
    }

    fill_path_impl(path, fill_rule, *ir, clip, blitter);
}

} // namespace tiny_skia::scan::path_aa

