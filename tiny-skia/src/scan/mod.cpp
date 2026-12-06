#include "scan/mod.hpp"
#include "geom.hpp"
#include "scan/hairline_aa.hpp"
#include <optional>

namespace tiny_skia::scan {

static void fill_int_rect(const IntRect& rect, const ScreenIntRect& clip, Blitter* blitter) {
    auto rr = rect.intersect(clip.to_int_rect());
    if (!rr) return;
    auto sr = IntRect_to_screen_int_rect(*rr);
    if (!sr) return;
    blitter->blit_rect(*sr);
}

void fill_rect(const Rect& rect, const ScreenIntRect& clip, Blitter* blitter) {
    auto r = rect.round();
    if (r) fill_int_rect(*r, clip, blitter);
}

void fill_rect_aa(const Rect& rect, const ScreenIntRect& clip, Blitter* blitter) {
    hairline_aa::fill_rect(rect, clip, blitter);
}

} // namespace tiny_skia::scan

