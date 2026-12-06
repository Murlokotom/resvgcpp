#include "scan/path.hpp"
#include "edge.hpp"
#include "edge_builder.hpp"
#include "fixed_point.hpp"
#include "geom.hpp"
#include <algorithm>
#include <vector>
#include <cassert>
#include <cmath>
#include <limits>

namespace tiny_skia::scan::path {

static constexpr double CONSERVATIVE_ROUND_BIAS = 0.5 + 1.5 / static_cast<double>(fdot6::ONE);

static int32_t round_down_to_int(float x) {
    double xx = static_cast<double>(x);
    xx -= CONSERVATIVE_ROUND_BIAS;
    double c = std::ceil(xx);
    if (c > static_cast<double>(std::numeric_limits<int32_t>::max())) return std::numeric_limits<int32_t>::max();
    if (c < static_cast<double>(std::numeric_limits<int32_t>::min())) return std::numeric_limits<int32_t>::min();
    return static_cast<int32_t>(c);
}

static int32_t round_up_to_int(float x) {
    double xx = static_cast<double>(x);
    xx += CONSERVATIVE_ROUND_BIAS;
    double f = std::floor(xx);
    if (f > static_cast<double>(std::numeric_limits<int32_t>::max())) return std::numeric_limits<int32_t>::max();
    if (f < static_cast<double>(std::numeric_limits<int32_t>::min())) return std::numeric_limits<int32_t>::min();
    return static_cast<int32_t>(f);
}

static std::optional<IntRect> conservative_round_to_int(const Rect& src) {
    return IntRect::from_ltrb(
        round_down_to_int(src.left()),
        round_down_to_int(src.top()),
        round_up_to_int(src.right()),
        round_up_to_int(src.bottom()));
}

static void remove_edge(size_t curr_idx, std::vector<Edge>& edges) {
    uint32_t prev = *edges[curr_idx].as_line().prev;
    uint32_t next = *edges[curr_idx].as_line().next;
    edges[prev].as_line().next = next;
    edges[next].as_line().prev = prev;
}

static void insert_edge_after(size_t curr_idx, size_t after_idx, std::vector<Edge>& edges) {
    edges[curr_idx].as_line().prev = static_cast<uint32_t>(after_idx);
    edges[curr_idx].as_line().next = edges[after_idx].as_line().next;
    uint32_t after_next_idx = *edges[after_idx].as_line().next;
    edges[after_next_idx].as_line().prev = static_cast<uint32_t>(curr_idx);
    edges[after_idx].as_line().next = static_cast<uint32_t>(curr_idx);
}

static void backward_insert_edge_based_on_x(size_t curr_idx, std::vector<Edge>& edges) {
    int32_t x = edges[curr_idx].as_line().x;
    size_t prev_idx = static_cast<size_t>(*edges[curr_idx].as_line().prev);
    while (prev_idx != 0) {
        if (edges[prev_idx].as_line().x > x) {
            prev_idx = static_cast<size_t>(*edges[prev_idx].as_line().prev);
        } else {
            break;
        }
    }
    size_t next_idx = static_cast<size_t>(*edges[prev_idx].as_line().next);
    if (next_idx != curr_idx) {
        remove_edge(curr_idx, edges);
        insert_edge_after(curr_idx, prev_idx, edges);
    }
}

static size_t backward_insert_start(size_t prev_idx, FDot16 x, std::vector<Edge>& edges) {
    while (edges[prev_idx].as_line().prev.has_value()) {
        prev_idx = static_cast<size_t>(*edges[prev_idx].as_line().prev);
        if (edges[prev_idx].as_line().x <= x) break;
    }
    return prev_idx;
}

static void insert_new_edges(size_t new_idx, int32_t curr_y, std::vector<Edge>& edges) {
    if (edges[new_idx].as_line().first_y != curr_y) return;
    size_t prev_idx = static_cast<size_t>(*edges[new_idx].as_line().prev);
    if (edges[prev_idx].as_line().x <= edges[new_idx].as_line().x) return;

    size_t start_idx = backward_insert_start(prev_idx, edges[new_idx].as_line().x, edges);
    for (;;) {
        size_t next_idx = static_cast<size_t>(*edges[new_idx].as_line().next);
        bool keep_edge = false;
        for (;;) {
            size_t after_idx = static_cast<size_t>(*edges[start_idx].as_line().next);
            if (after_idx == new_idx) { keep_edge = true; break; }
            if (edges[after_idx].as_line().x >= edges[new_idx].as_line().x) break;
            start_idx = after_idx;
        }
        if (!keep_edge) {
            remove_edge(new_idx, edges);
            insert_edge_after(new_idx, start_idx, edges);
        }
        start_idx = new_idx;
        new_idx = next_idx;
        if (edges[new_idx].as_line().first_y != curr_y) break;
    }
}

static void walk_edges(FillRule fill_rule, uint32_t start_y, uint32_t stop_y, uint32_t right_clip, std::vector<Edge>& edges, Blitter* blitter) {
    uint32_t curr_y = start_y;
    int32_t winding_mask = (fill_rule == FillRule::EvenOdd) ? 1 : -1;

    for (;;) {
        int32_t w = 0;
        uint32_t left = 0;
        int32_t prev_x = edges[0].as_line().x;

        size_t curr_idx = static_cast<size_t>(*edges[0].as_line().next);
        while (edges[curr_idx].as_line().first_y <= static_cast<int32_t>(curr_y)) {
            assert(edges[curr_idx].as_line().last_y >= static_cast<int32_t>(curr_y));

            int32_t x_i32 = fdot16::round_to_i32(edges[curr_idx].as_line().x);
            uint32_t x = static_cast<uint32_t>(std::max(0, x_i32));

            if ((w & winding_mask) == 0) left = x;
            w += static_cast<int32_t>(edges[curr_idx].as_line().winding);
            if ((w & winding_mask) == 0) {
                if (x >= left) {
                    auto width = LengthU32::new_(x - left);
                    if (width) blitter->blit_h(left, curr_y, *width);
                }
            }

            uint32_t next_idx_u = *edges[curr_idx].as_line().next;
            int32_t new_x = 0;

            if (edges[curr_idx].as_line().last_y == static_cast<int32_t>(curr_y)) {
                auto* line = std::get_if<LineEdge>(&edges[curr_idx].v);
                auto* quad = std::get_if<QuadraticEdge>(&edges[curr_idx].v);
                auto* cubic = std::get_if<CubicEdge>(&edges[curr_idx].v);
                if (line) {
                    remove_edge(curr_idx, edges);
                } else if (quad) {
                    if (quad->curve_count > 0 && quad->update()) {
                        new_x = quad->line.x;
                        if (new_x < prev_x) backward_insert_edge_based_on_x(curr_idx, edges);
                        else prev_x = new_x;
                    } else {
                        remove_edge(curr_idx, edges);
                    }
                } else if (cubic) {
                    if (cubic->curve_count < 0 && cubic->update()) {
                        assert(cubic->line.first_y == static_cast<int32_t>(curr_y) + 1);
                        new_x = cubic->line.x;
                        if (new_x < prev_x) backward_insert_edge_based_on_x(curr_idx, edges);
                        else prev_x = new_x;
                    } else {
                        remove_edge(curr_idx, edges);
                    }
                } else {
                    remove_edge(curr_idx, edges);
                }
            } else {
                assert(edges[curr_idx].as_line().last_y > static_cast<int32_t>(curr_y));
                new_x = edges[curr_idx].as_line().x + edges[curr_idx].as_line().dx;
                edges[curr_idx].as_line().x = new_x;
                if (new_x < prev_x) backward_insert_edge_based_on_x(curr_idx, edges);
                else prev_x = new_x;
            }

            curr_idx = static_cast<size_t>(next_idx_u);
        }

        if ((w & winding_mask) != 0) {
            if (right_clip >= left) {
                auto width = LengthU32::new_(right_clip - left);
                if (width) blitter->blit_h(left, curr_y, *width);
            }
        }

        curr_y += 1;
        if (curr_y >= stop_y) break;
        insert_new_edges(curr_idx, static_cast<int32_t>(curr_y), edges);
    }
}

void fill_path_impl(const Path& path, FillRule fill_rule, const ScreenIntRect& clip_rect,
                           int32_t start_y, int32_t stop_y, int32_t shift_edges_up,
                           bool path_contained_in_clip, Blitter* blitter) {
    auto shifted_clip_opt = ShiftedIntRect::new_(clip_rect, shift_edges_up);
    if (!shifted_clip_opt) return;
    auto shifted_clip = *shifted_clip_opt;

    const ShiftedIntRect* clip_ptr = path_contained_in_clip ? nullptr : &shifted_clip;
    auto edges_opt = BasicEdgeBuilder::build_edges(path, clip_ptr, shift_edges_up);
    if (!edges_opt) return;
    std::vector<Edge> edges = std::move(*edges_opt);

    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
        int32_t va = a.as_line().first_y;
        int32_t vb = b.as_line().first_y;
        int32_t xa = a.as_line().x;
        int32_t xb = b.as_line().x;
        if (va == vb) return xa < xb;
        return va < vb;
    });

    for (size_t i = 0; i < edges.size(); ++i) {
        edges[i].as_line().prev = static_cast<uint32_t>(i + 0);
        edges[i].as_line().next = static_cast<uint32_t>(i + 2);
    }

    const int32_t EDGE_HEAD_Y = std::numeric_limits<int32_t>::min();
    const int32_t EDGE_TAIL_Y = std::numeric_limits<int32_t>::max();

    {
        LineEdge head;
        head.prev = std::nullopt;
        head.next = 1u;
        head.x = std::numeric_limits<int32_t>::min();
        head.first_y = EDGE_HEAD_Y;
        head.last_y = 0; head.dx = 0; head.winding = 0;
        edges.insert(edges.begin(), Edge(head));
    }
    {
        LineEdge tail;
        tail.prev = static_cast<uint32_t>(edges.size() - 1);
        tail.next = std::nullopt;
        tail.x = 0; tail.dx = 0; tail.winding = 0; tail.last_y = 0;
        tail.first_y = EDGE_TAIL_Y;
        edges.push_back(Edge(tail));
    }

    start_y <<= shift_edges_up;
    stop_y <<= shift_edges_up;

    int32_t top = static_cast<int32_t>(shifted_clip.shifted().y());
    if (!path_contained_in_clip && start_y < top) start_y = top;
    int32_t bottom = static_cast<int32_t>(shifted_clip.shifted().bottom());
    if (!path_contained_in_clip && stop_y > bottom) stop_y = bottom;

    if (start_y < 0 || stop_y < 0) return;
    uint32_t uy_start = static_cast<uint32_t>(start_y);
    uint32_t uy_stop = static_cast<uint32_t>(stop_y);

    walk_edges(fill_rule, uy_start, uy_stop, static_cast<uint32_t>(shifted_clip.shifted().right()), edges, blitter);
}

void fill_path(const Path& path, FillRule fill_rule, const ScreenIntRect& clip, Blitter* blitter) {
    auto ir = conservative_round_to_int(path.bounds());
    if (!ir) return;

    bool path_contained_in_clip = false;
    if (auto bounds = IntRect_to_screen_int_rect(*ir)) {
        path_contained_in_clip = clip.contains(*bounds);
    } else {
        path_contained_in_clip = false;
    }

    fill_path_impl(path, fill_rule, clip, ir->y(), ir->bottom(), 0, path_contained_in_clip, blitter);
}

} // namespace tiny_skia::scan::path

