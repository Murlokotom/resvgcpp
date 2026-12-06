// Port of read-fonts-0.47.0/src/tables/glyf/outline/path.rs

#include "tables/glyf/outline/path.hpp"

namespace read_fonts::tables::glyf::outline {

namespace {

struct ContourPoint {
    int32_t x = 0;
    int32_t y = 0;
    PointFlags flags;

    /// Port of `F26Dot6::to_f32`: the outline is stored in 26.6, so a raw
    /// coordinate is `bits / 64`.
    static float bits_to_f32(int32_t bits) { return float(bits) * (1.0f / 64.0f); }

    float x_f32() const { return bits_to_f32(x); }
    float y_f32() const { return bits_to_f32(y); }

    /// Port of `ContourPoint::midpoint` for `F26Dot6`: `midpoint_i32` runs on
    /// the 26.6 raw bits, which is what keeps a half-unit midpoint (163.5)
    /// instead of rounding it away. The other point's flags come along.
    ContourPoint midpoint(const ContourPoint& other) const {
        return ContourPoint{midpoint_i32(x, other.x), midpoint_i32(y, other.y), other.flags};
    }
};

/// Port of `PendingState`.
struct PendingState {
    enum class Kind { Empty, Quad, Cubic, TwoCubics } kind = Kind::Empty;
    ContourPoint a;
    ContourPoint b;

    bool emit(const ContourPoint& point, PathSink& sink) {
        switch (kind) {
            case Kind::Empty: {
                if (point.flags.is_off_curve_quad()) {
                    kind = Kind::Quad;
                    a = point;
                } else if (point.flags.is_off_curve_cubic()) {
                    kind = Kind::Cubic;
                    a = point;
                } else {
                    sink.line_to(point.x_f32(), point.y_f32());
                }
                return true;
            }
            case Kind::Quad: {
                if (point.flags.is_off_curve_quad()) {
                    // Two quads in a row imply an on-curve point between them.
                    const auto p = a.midpoint(point);
                    sink.quad_to(a.x_f32(), a.y_f32(), p.x_f32(), p.y_f32());
                    a = point;
                } else if (point.flags.is_off_curve_cubic()) {
                    return false;
                } else {
                    sink.quad_to(a.x_f32(), a.y_f32(), point.x_f32(), point.y_f32());
                    kind = Kind::Empty;
                }
                return true;
            }
            case Kind::Cubic: {
                if (point.flags.is_off_curve_cubic()) {
                    kind = Kind::TwoCubics;
                    b = point;
                } else {
                    return false;
                }
                return true;
            }
            case Kind::TwoCubics: {
                if (point.flags.is_off_curve_quad()) {
                    return false;
                } else if (point.flags.is_off_curve_cubic()) {
                    // Three cubics in a row imply an on-curve point too.
                    const auto p = b.midpoint(point);
                    sink.curve_to(a.x_f32(), a.y_f32(), b.x_f32(), b.y_f32(), p.x_f32(),
                                  p.y_f32());
                    kind = Kind::Cubic;
                    a = point;
                } else {
                    sink.curve_to(a.x_f32(), a.y_f32(), b.x_f32(), b.y_f32(), point.x_f32(),
                                  point.y_f32());
                    kind = Kind::Empty;
                }
                return true;
            }
        }
        return true;
    }

    bool finish(ContourPoint start_point, PathSink& sink) {
        if (kind != Kind::Empty) {
            // A contour always ends on an explicit on-curve point.
            start_point.flags = PointFlags::on_curve();
            if (!emit(start_point, sink)) return false;
        }
        sink.close();
        return true;
    }
};

bool walk_contour(size_t len, const types::Point<int32_t>* points, const PointFlags* flags,
                  PathContourStart start, PathSink& sink) {
    if (len == 0) return true;

    auto point_at = [&](size_t ix) {
        return ContourPoint{points[ix].x, points[ix].y, flags[ix]};
    };

    const auto first = point_at(0);
    // Where to begin, then `count` points from `base`, wrapping.
    ContourPoint start_point;
    size_t base = 0;
    size_t count = 0;

    if (first.flags.is_on_curve()) {
        start_point = first;
        base = 1;
        count = len - 1;
    } else if (first.flags.is_off_curve_cubic()) {
        const auto last = point_at(len - 1);
        if (last.flags.is_on_curve()) {
            start_point = last;
            base = 0;
            count = len - 1;
        } else if (last.flags.is_off_curve_cubic()) {
            // ISO OFF treats the first point as the first cubic control,
            // including contours consisting entirely of cubic controls.
            start_point = last.midpoint(first);
            base = 0;
            count = len;
        } else {
            return false;
        }
    } else {
        switch (start) {
            case PathContourStart::ScanBackward: {
                const auto last = point_at(len - 1);
                if (last.flags.is_on_curve()) {
                    start_point = last;
                    base = 0;
                    count = len - 1;
                } else if (last.flags.is_off_curve_quad()) {
                    start_point = last.midpoint(first);
                    base = 0;
                    count = len;
                } else {
                    return false;
                }
                break;
            }
            case PathContourStart::ScanForward: {
                if (len < 2) {
                    // A single off-curve point is not a contour.
                    return true;
                }
                const auto second = point_at(1);
                if (second.flags.is_on_curve()) {
                    start_point = second;
                    base = 2;
                    count = len;
                } else if (second.flags.is_off_curve_quad()) {
                    start_point = first.midpoint(second);
                    base = 1;
                    count = len;
                } else {
                    return false;
                }
                break;
            }
        }
    }

    sink.move_to(start_point.x_f32(), start_point.y_f32());
    PendingState state;

    // The walk runs off the end at most once, so it is two straight runs
    // rather than one indexed modulo `len`.
    const size_t wrapped = (base + count) > len ? (base + count) - len : 0;
    for (size_t ix = base; ix < base + count - wrapped; ++ix) {
        if (!state.emit(point_at(ix), sink)) return false;
    }
    for (size_t ix = 0; ix < wrapped; ++ix) {
        if (!state.emit(point_at(ix), sink)) return false;
    }
    return state.finish(start_point, sink);
}

} // namespace

bool outline_to_path(std::span<const types::Point<int32_t>> points,
                     std::span<const PointFlags> flags,
                     std::span<const uint16_t> contours,
                     PathContourStart start,
                     PathSink& sink) {
    if (flags.size() != points.size()) return false;

    size_t base = 0;
    for (uint16_t end_u16 : contours) {
        const size_t end = size_t(end_u16);
        if (end < base || end >= points.size()) return false;
        if (!walk_contour(end - base + 1, points.data() + base, flags.data() + base, start, sink))
            return false;
        base = end + 1;
    }
    return true;
}

} // namespace read_fonts::tables::glyf::outline
