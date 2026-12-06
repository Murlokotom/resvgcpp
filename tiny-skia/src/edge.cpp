#include "edge.hpp"
#include "geom.hpp"
#include <cmath>
#include <utility>
#include <algorithm>
#include <bit>

namespace tiny_skia {

static constexpr int32_t MAX_COEFF_SHIFT = 6;

static inline FDot6 compute_dy(FDot6 top, FDot6 y0) {
    return left_shift(top, 6) + 32 - y0;
}

static inline FDot6 cheap_distance(FDot6 dx, FDot6 dy) {
    dx = std::abs(dx);
    dy = std::abs(dy);
    if (dx > dy) return dx + (dy >> 1);
    return dy + (dx >> 1);
}

static inline int32_t diff_to_shift(FDot6 dx, FDot6 dy, int32_t shift_aa) {
    FDot6 dist = cheap_distance(dx, dy);
    dist = (dist + (1 << (2 + shift_aa))) >> (3 + shift_aa);
    uint32_t u = static_cast<uint32_t>(dist);
    int32_t lz = (u == 0) ? 32 : static_cast<int32_t>(std::countl_zero(u));
    return (32 - lz) >> 1;
}

static inline FDot16 fdot6_to_fixed_div2(FDot6 value) {
    return left_shift(value, 16 - 6 - 1);
}

static inline FDot16 fdot6_up_shift(FDot6 x, int32_t up_shift) {
    assert((left_shift(x, up_shift) >> up_shift) == x);
    return left_shift(x, up_shift);
}

static inline FDot6 cubic_delta_from_line(FDot6 a, FDot6 b, FDot6 c, FDot6 d) {
    int32_t one_third = ((a * 8 - b * 15 + 6 * c + d) * 19) >> 9;
    int32_t two_third = ((a + 6 * b - c * 15 + d * 8) * 19) >> 9;
    return std::max(std::abs(one_third), std::abs(two_third));
}

// --- LineEdge ---

std::optional<LineEdge> LineEdge::new_(Point p0, Point p1, int32_t shift) {
    float scale = static_cast<float>(1 << (shift + 6));
    FDot6 x0 = static_cast<int32_t>(p0.x * scale);
    FDot6 y0 = static_cast<int32_t>(p0.y * scale);
    FDot6 x1 = static_cast<int32_t>(p1.x * scale);
    FDot6 y1 = static_cast<int32_t>(p1.y * scale);

    int8_t winding = 1;
    if (y0 > y1) {
        std::swap(x0, x1);
        std::swap(y0, y1);
        winding = -1;
    }

    int32_t top = fdot6::round(y0);
    int32_t bot = fdot6::round(y1);

    if (top == bot) return std::nullopt;

    // Port of edge.rs LineEdge::new: `let slope = fdot6::div(x1 - x0, y1 - y0)`.
    // fdot6::div itself picks the safe 64-bit path when the value doesn't fit
    // into i16, so the old heuristic (slope < 0 || slope > dy -> fast_div) is
    // wrong here: it can trip the fast_div assert on large slopes.
    FDot16 dx = fdot6::div(x1 - x0, y1 - y0);

    FDot6 dy_fdot6 = compute_dy(top, y0);

    LineEdge e;
    e.next = std::nullopt;
    e.prev = std::nullopt;
    e.x = fdot6::to_fdot16(x0 + fdot16::mul(dx, dy_fdot6));
    e.dx = dx;
    e.first_y = top;
    e.last_y = bot - 1;
    e.winding = winding;
    return e;
}

bool LineEdge::intersects_clip(const ScreenIntRect& /*clip*/) const { return true; }

bool LineEdge::update(FDot16 x0_in, FDot16 y0, FDot16 x1_in, FDot16 y1) {
    y0 >>= 10;
    y1 >>= 10;
    assert(y0 <= y1);
    int32_t top = fdot6::round(static_cast<FDot6>(y0));
    int32_t bot = fdot6::round(static_cast<FDot6>(y1));
    assert(top <= bot);
    if (top == bot) return false;

    x0_in >>= 10;
    x1_in >>= 10;

    // Port of edge.rs LineEdge::update: `let slope = fdot6::div(x1 - x0, y1 - y0)`.
    FDot16 slope = fdot6::div(x1_in - x0_in, y1 - y0);
    FDot6 dy = compute_dy(top, static_cast<FDot6>(y0));

    this->x = fdot6::to_fdot16(x0_in + fdot16::mul(slope, dy));
    this->dx = slope;
    this->first_y = top;
    this->last_y = bot - 1;
    return true;
}

void LineEdge::chop_line_with_clip(const ScreenIntRect& clip) {
    int32_t top = clip.top();
    while (top < first_y) { x += dx; top += 1; }
    first_y = top;
    last_y = std::min(last_y, static_cast<int32_t>(clip.bottom()) - 1);
}

int32_t LineEdge::x_at_y(int32_t y) const {
    assert(y >= first_y);
    assert(y <= last_y);
    if (is_vertical()) return x;
    int32_t delta_y = y - first_y;
    return x + left_shift(dx, delta_y);
}

// --- QuadraticEdge ---

std::optional<QuadraticEdge> QuadraticEdge::new_(const Point points[3], int32_t shift) {
    auto q = QuadraticEdge{};
    // new2 logic inline to match Rust
    float scale = static_cast<float>(1 << (shift + 6));
    int32_t x0 = static_cast<int32_t>(points[0].x * scale);
    int32_t y0 = static_cast<int32_t>(points[0].y * scale);
    int32_t x1 = static_cast<int32_t>(points[1].x * scale);
    int32_t y1 = static_cast<int32_t>(points[1].y * scale);
    int32_t x2 = static_cast<int32_t>(points[2].x * scale);
    int32_t y2 = static_cast<int32_t>(points[2].y * scale);

    int8_t winding = 1;
    if (y0 > y2) {
        std::swap(x0, x2);
        std::swap(y0, y2);
        winding = -1;
    }
    assert(y0 <= y1 && y1 <= y2);

    int32_t top = fdot6::round(y0);
    int32_t bottom = fdot6::round(y2);
    if (top == bottom) return std::nullopt;

    int32_t curve_shift_i;
    {
        int32_t dx_s = (left_shift(x1, 1) - x0 - x2) >> 2;
        int32_t dy_s = (left_shift(y1, 1) - y0 - y2) >> 2;
        curve_shift_i = diff_to_shift(dx_s, dy_s, shift);
        assert(curve_shift_i >= 0);
    }
    if (curve_shift_i == 0) curve_shift_i = 1;
    else if (curve_shift_i > MAX_COEFF_SHIFT) curve_shift_i = MAX_COEFF_SHIFT;

    int8_t curve_count = static_cast<int8_t>(1 << curve_shift_i);
    uint8_t curve_shift = static_cast<uint8_t>(curve_shift_i - 1);

    int32_t a = fdot6_to_fixed_div2(x0 - x1 - x1 + x2);
    int32_t b = fdot6::to_fdot16(x1 - x0);
    FDot16 qx = fdot6::to_fdot16(x0);
    FDot16 qdx = b + (a >> curve_shift_i);
    FDot16 qddx = a >> (curve_shift_i - 1);

    a = fdot6_to_fixed_div2(y0 - y1 - y1 + y2);
    b = fdot6::to_fdot16(y1 - y0);
    FDot16 qy = fdot6::to_fdot16(y0);
    FDot16 qdy = b + (a >> curve_shift_i);
    FDot16 qddy = a >> (curve_shift_i - 1);

    FDot16 q_last_x = fdot6::to_fdot16(x2);
    FDot16 q_last_y = fdot6::to_fdot16(y2);

    q.line = LineEdge{};
    q.line.winding = winding;
    q.curve_count = curve_count;
    q.curve_shift = curve_shift;
    q.qx = qx; q.qy = qy; q.qdx = qdx; q.qdy = qdy; q.qddx = qddx; q.qddy = qddy;
    q.q_last_x = q_last_x; q.q_last_y = q_last_y;

    if (q.update()) return q;
    return std::nullopt;
}

bool QuadraticEdge::update() {
    bool success = false;
    int count = curve_count;
    FDot16 oldx = qx;
    FDot16 oldy = qy;
    FDot16 dxv = qdx;
    FDot16 dyv = qdy;
    FDot16 newx = 0, newy = 0;
    int shift = curve_shift;

    assert(count > 0);

    for (;;) {
        count -= 1;
        if (count > 0) {
            newx = oldx + (dxv >> shift);
            dxv += qddx;
            newy = oldy + (dyv >> shift);
            dyv += qddy;
        } else {
            newx = q_last_x;
            newy = q_last_y;
        }
        success = line.update(oldx, oldy, newx, newy);
        oldx = newx; oldy = newy;
        if (count == 0 || success) break;
    }

    qx = newx; qy = newy; qdx = dxv; qdy = dyv;
    curve_count = static_cast<int8_t>(count);
    return success;
}

// --- CubicEdge ---

std::optional<CubicEdge> CubicEdge::new_(const Point points[4], int32_t shift) {
    auto c = new2(points, shift, true);
    if (!c) return std::nullopt;
    if (c->update()) return c;
    return std::nullopt;
}

std::optional<CubicEdge> CubicEdge::new2(const Point points[4], int32_t shift, bool sort_y) {
    float scale = static_cast<float>(1 << (shift + 6));
    int32_t x0 = static_cast<int32_t>(points[0].x * scale);
    int32_t y0 = static_cast<int32_t>(points[0].y * scale);
    int32_t x1 = static_cast<int32_t>(points[1].x * scale);
    int32_t y1 = static_cast<int32_t>(points[1].y * scale);
    int32_t x2 = static_cast<int32_t>(points[2].x * scale);
    int32_t y2 = static_cast<int32_t>(points[2].y * scale);
    int32_t x3 = static_cast<int32_t>(points[3].x * scale);
    int32_t y3 = static_cast<int32_t>(points[3].y * scale);

    int8_t winding = 1;
    if (sort_y && y0 > y3) {
        std::swap(x0, x3);
        std::swap(x1, x2);
        std::swap(y0, y3);
        std::swap(y1, y2);
        winding = -1;
    }

    int32_t top = fdot6::round(y0);
    int32_t bot = fdot6::round(y3);

    if (sort_y && top == bot) return std::nullopt;

    {
        int32_t dx = cubic_delta_from_line(x0, x1, x2, x3);
        int32_t dy = cubic_delta_from_line(y0, y1, y2, y3);
        shift = diff_to_shift(dx, dy, 2) + 1;
    }
    assert(shift > 0);
    if (shift > MAX_COEFF_SHIFT) shift = MAX_COEFF_SHIFT;

    int32_t up_shift = 6;
    int32_t down_shift = shift + up_shift - 10;
    if (down_shift < 0) { down_shift = 0; up_shift = 10 - shift; }

    int8_t curve_count = static_cast<int8_t>(left_shift(-1, shift));
    uint8_t curve_shift = static_cast<uint8_t>(shift);
    uint8_t dshift = static_cast<uint8_t>(down_shift);

    int32_t b = fdot6_up_shift(3 * (x1 - x0), up_shift);
    int32_t c = fdot6_up_shift(3 * (x0 - x1 - x1 + x2), up_shift);
    int32_t d = fdot6_up_shift(x3 + 3 * (x1 - x2) - x0, up_shift);

    FDot16 cx = fdot6::to_fdot16(x0);
    FDot16 cdx = b + (c >> shift) + (d >> (2 * shift));
    FDot16 cddx = 2 * c + ((3 * d) >> (shift - 1));
    FDot16 cdddx = (3 * d) >> (shift - 1);

    b = fdot6_up_shift(3 * (y1 - y0), up_shift);
    c = fdot6_up_shift(3 * (y0 - y1 - y1 + y2), up_shift);
    d = fdot6_up_shift(y3 + 3 * (y1 - y2) - y0, up_shift);

    FDot16 cy = fdot6::to_fdot16(y0);
    FDot16 cdy = b + (c >> shift) + (d >> (2 * shift));
    FDot16 cddy = 2 * c + ((3 * d) >> (shift - 1));
    FDot16 cdddy = (3 * d) >> (shift - 1);

    FDot16 c_last_x = fdot6::to_fdot16(x3);
    FDot16 c_last_y = fdot6::to_fdot16(y3);

    CubicEdge ce;
    ce.line = LineEdge{};
    ce.line.winding = winding;
    ce.curve_count = curve_count;
    ce.curve_shift = curve_shift;
    ce.dshift = dshift;
    ce.cx = cx; ce.cy = cy;
    ce.cdx = cdx; ce.cdy = cdy;
    ce.cddx = cddx; ce.cddy = cddy;
    ce.cdddx = cdddx; ce.cdddy = cdddy;
    ce.c_last_x = c_last_x; ce.c_last_y = c_last_y;
    return ce;
}

bool CubicEdge::update() {
    bool success = false;
    int count = curve_count;
    FDot16 oldx = cx;
    FDot16 oldy = cy;
    FDot16 newx = 0, newy = 0;
    int ddshift = curve_shift;
    int dshift_i = dshift;

    assert(count < 0);

    for (;;) {
        count += 1;
        if (count < 0) {
            newx = oldx + (cdx >> dshift_i);
            cdx += cddx >> ddshift;
            cddx += cdddx;

            newy = oldy + (cdy >> dshift_i);
            cdy += cddy >> ddshift;
            cddy += cdddy;
        } else {
            newx = c_last_x;
            newy = c_last_y;
        }

        if (newy < oldy) newy = oldy;

        success = line.update(oldx, oldy, newx, newy);
        oldx = newx; oldy = newy;
        if (count == 0 || success) break;
    }

    cx = newx; cy = newy; curve_count = static_cast<int8_t>(count);
    return success;
}

// --- Edge ---

LineEdge& Edge::as_line() {
    if (auto* l = std::get_if<LineEdge>(&v)) return *l;
    if (auto* q = std::get_if<QuadraticEdge>(&v)) return q->line;
    return std::get<CubicEdge>(v).line;
}

const LineEdge& Edge::as_line() const {
    if (auto* l = std::get_if<LineEdge>(&v)) return *l;
    if (auto* q = std::get_if<QuadraticEdge>(&v)) return q->line;
    return std::get<CubicEdge>(v).line;
}

} // namespace tiny_skia

