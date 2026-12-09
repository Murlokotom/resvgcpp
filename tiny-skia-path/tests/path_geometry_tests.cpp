#include <cassert>
#include <iostream>

#include "path_geometry.hpp"
#include "floating_point.hpp"

using namespace tiny_skia_path;
using namespace tiny_skia_path::path_geometry;

static void eval_cubic_at_1() {
    [[maybe_unused]] Point src[4] = {
        Point::from_xy(30.0f, 40.0f),
        Point::from_xy(30.0f, 40.0f),
        Point::from_xy(171.0f, 45.0f),
        Point::from_xy(180.0f, 155.0f),
    };

    assert(eval_cubic_pos_at(src, *NormalizedF32::new_(0.0f)) == Point::from_xy(30.0f, 40.0f));
    assert(eval_cubic_tangent_at(src, *NormalizedF32::new_(0.0f)) == Point::from_xy(141.0f, 5.0f));
}

static void find_cubic_max_curvature_1() {
    Point src[4] = {
        Point::from_xy(20.0f, 160.0f),
        Point::from_xy(20.0001f, 160.0f),
        Point::from_xy(160.0f, 20.0f),
        Point::from_xy(160.0001f, 20.0f),
    };

    NormalizedF32 t_values[3] = {*NormalizedF32::new_(0.0f), *NormalizedF32::new_(0.0f), *NormalizedF32::new_(0.0f)};
    [[maybe_unused]] size_t n = find_cubic_max_curvature(src, t_values);

    assert(n == 3);
    assert(t_values[0] == *NormalizedF32::new_(0.0f));
    assert(t_values[1] == *NormalizedF32::new_(0.5f));
    assert(t_values[2] == *NormalizedF32::new_(1.0f));
}

int main() {
    eval_cubic_at_1();
    find_cubic_max_curvature_1();
    std::cout << "path_geometry_tests: OK\n";
    return 0;
}
