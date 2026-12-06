// Port of tiny-skia-path/src/path_builder.rs

#pragma once

#include <vector>
#include <optional>
#include "lib.hpp"
#include "rect.hpp"
#include "path.hpp"

namespace tiny_skia_path {

enum class PathDirection {
    CW,
    CCW,
};

struct PathBuilder {
    std::vector<PathVerb> verbs;
    std::vector<Point> points;
    size_t last_move_to_index = 0;
    bool move_to_required = true;

    PathBuilder() = default;

    static PathBuilder new_() { return PathBuilder{}; }
    static PathBuilder with_capacity(size_t verbs_capacity, size_t points_capacity);
    static Path from_rect(const Rect& rect);
    static std::optional<Path> from_circle(float cx, float cy, float radius);
    static std::optional<Path> from_oval(const Rect& oval);

    void reserve(size_t additional_verbs, size_t additional_points);
    size_t len() const { return verbs.size(); }
    bool is_empty() const { return verbs.empty(); }

    void move_to(float x, float y);
    void line_to(float x, float y);
    void quad_to(float x1, float y1, float x, float y);
    void quad_to_pt(Point p1, Point p);
    void conic_to(float x1, float y1, float x, float y, float weight);
    void conic_points_to(Point pt1, Point pt2, float weight);
    void cubic_to(float x1, float y1, float x2, float y2, float x, float y);
    void cubic_to_pt(Point p1, Point p2, Point p);
    void close();

    std::optional<Point> last_point() const;
    void set_last_point(Point pt);
    bool is_zero_length_since_point(size_t start_pt_index) const;

    void push_rect(const Rect& rect);
    void push_oval(const Rect& oval);
    void push_circle(float x, float y, float r);
    void push_path(const Path& other);
    void push_path_builder(const PathBuilder& other);
    void reverse_path_to(const PathBuilder& other);
    void clear();

    std::optional<Path> finish() &&;
    std::optional<Path> finish() const & { auto copy = *this; return std::move(copy).finish(); }

private:
    void inject_move_to_if_needed();
};

inline PathBuilder Path_clear(Path&& p) {
    PathBuilder pb;
    pb.verbs = std::move(p.verbs_);
    pb.points = std::move(p.points_);
    pb.last_move_to_index = 0;
    pb.move_to_required = true;
    return pb;
}

} // namespace tiny_skia_path
