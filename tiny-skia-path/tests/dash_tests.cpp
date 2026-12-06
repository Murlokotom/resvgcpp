#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

#include "dash.hpp"
#include "path.hpp"
#include "path_builder.hpp"

using namespace tiny_skia_path;

static void test() {
    assert(!StrokeDash::new_({}, 0.0f).has_value());
    assert(!StrokeDash::new_({1.0f}, 0.0f).has_value());
    assert(!StrokeDash::new_({1.0f, 2.0f, 3.0f}, 0.0f).has_value());
    assert(!StrokeDash::new_({1.0f, -2.0f}, 0.0f).has_value());
    assert(!StrokeDash::new_({0.0f, 0.0f}, 0.0f).has_value());
    assert(!StrokeDash::new_({1.0f, -1.0f}, 0.0f).has_value());
    assert(!StrokeDash::new_({1.0f, 1.0f}, INFINITY).has_value());
    assert(!StrokeDash::new_({1.0f, INFINITY}, 0.0f).has_value());
}

static void bug_26() {
    PathBuilder pb;
    pb.move_to(665.54f, 287.3f);
    pb.line_to(675.67f, 273.04f);
    pb.line_to(675.52f, 271.32f);
    pb.line_to(674.79f, 269.61f);
    pb.line_to(674.05f, 268.04f);
    pb.line_to(672.88f, 266.47f);
    pb.line_to(671.27f, 264.9f);
    auto path = std::move(pb).finish();
    assert(path.has_value());

    auto stroke_dash = StrokeDash::new_({6.0f, 4.5f}, 0.0f);
    assert(stroke_dash.has_value());

    assert(path->dash(*stroke_dash, 1.0f).has_value());
}

int main() {
    test();
    bug_26();
    std::cout << "dash_tests: OK\n";
    return 0;
}
