#include <bit>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <optional>

#include "path.hpp"
#include "path_builder.hpp"
#include "stroker.hpp"

using namespace tiny_skia_path;

[[maybe_unused]] static PathSegment new_move_to(float x, float y) { return PathSegment::MoveTo(Point::from_xy(x, y)); }
[[maybe_unused]] static PathSegment new_line_to(float x, float y) { return PathSegment::LineTo(Point::from_xy(x, y)); }
[[maybe_unused]] static PathSegment new_close() { return PathSegment{PathSegment::Kind::Close, {}, {}, {}}; }

static float f32_from_bits(uint32_t v) { return std::bit_cast<float>(v); }

static void test_auto_close() {
    // A triangle.
    PathBuilder pb;
    pb.move_to(10.0f, 10.0f);
    pb.line_to(20.0f, 50.0f);
    pb.line_to(30.0f, 10.0f);
    pb.close();
    auto path = std::move(pb).finish();
    assert(path.has_value());

    Stroke stroke;
    auto stroke_path = PathStroker::new_().stroke(*path, stroke, 1.0f);
    assert(stroke_path.has_value());

    auto iter = stroke_path->segments();
    iter.set_auto_close(true);

    assert(*iter.next() == new_move_to(10.485071f, 9.878732f));
    assert(*iter.next() == new_line_to(20.485071f, 49.878731f));
    assert(*iter.next() == new_line_to(20.0f, 50.0f));
    assert(*iter.next() == new_line_to(19.514929f, 49.878731f));
    assert(*iter.next() == new_line_to(29.514929f, 9.878732f));
    assert(*iter.next() == new_line_to(30.0f, 10.0f));
    assert(*iter.next() == new_line_to(30.0f, 10.5f));
    assert(*iter.next() == new_line_to(10.0f, 10.5f));
    assert(*iter.next() == new_line_to(10.0f, 10.0f));
    assert(*iter.next() == new_line_to(10.485071f, 9.878732f));
    assert(*iter.next() == new_close());
    assert(*iter.next() == new_move_to(9.3596115f, 9.5f));
    assert(*iter.next() == new_line_to(30.640388f, 9.5f));
    assert(*iter.next() == new_line_to(20.485071f, 50.121269f));
    assert(*iter.next() == new_line_to(19.514929f, 50.121269f));
    assert(*iter.next() == new_line_to(9.514929f, 10.121268f));
    assert(*iter.next() == new_line_to(9.3596115f, 9.5f));
    assert(*iter.next() == new_close());
    assert(!iter.next().has_value());
}

static void test_cubic_1() {
    PathBuilder pb;
    pb.move_to(51.0161362f, 1511.52478f);
    pb.cubic_to(51.0161362f, 1511.52478f, 51.0161362f, 1511.52478f, 51.0161362f, 1511.52478f);
    auto path = std::move(pb).finish();
    assert(path.has_value());

    Stroke stroke;
    stroke.width = 0.394537568f;

    assert(!PathStroker::new_().stroke(*path, stroke, 1.0f).has_value());
}

static void test_cubic_2() {
    PathBuilder pb;
    pb.move_to(f32_from_bits(0x424c1086u), f32_from_bits(0x44bcf0cbu)); // 51.0161362, 1511.52478
    pb.cubic_to(
        f32_from_bits(0x424c107cu), f32_from_bits(0x44bcf0cbu), // 51.0160980, 1511.52478
        f32_from_bits(0x424c10c2u), f32_from_bits(0x44bcf0cbu), // 51.0163651, 1511.52478
        f32_from_bits(0x424c1119u), f32_from_bits(0x44bcf0cau)  // 51.0166969, 1511.52466
    );
    auto path = std::move(pb).finish();
    assert(path.has_value());

    Stroke stroke;
    stroke.width = 0.394537568f;

    assert(PathStroker::new_().stroke(*path, stroke, 1.0f).has_value());
}

static void test_big() {
    PathBuilder pb;
    pb.move_to(f32_from_bits(0x46380000u), f32_from_bits(0xc6380000u)); // 11776, -11776
    pb.line_to(f32_from_bits(0x46a00000u), f32_from_bits(0xc6a00000u)); // 20480, -20480
    pb.line_to(f32_from_bits(0x468c0000u), f32_from_bits(0xc68c0000u)); // 17920, -17920
    pb.line_to(f32_from_bits(0x46100000u), f32_from_bits(0xc6100000u)); // 9216, -9216
    pb.line_to(f32_from_bits(0x46380000u), f32_from_bits(0xc6380000u)); // 11776, -11776
    pb.close();
    auto path = std::move(pb).finish();
    assert(path.has_value());

    Stroke stroke;
    stroke.width = 1.49679073e+10f;

    assert(PathStroker::new_().stroke(*path, stroke, 1.0f).has_value());
}

static void test_quad_stroker_one_off() {
    PathBuilder pb;
    pb.move_to(f32_from_bits(0x43c99223u), f32_from_bits(0x42b7417eu));
    pb.quad_to(
        f32_from_bits(0x4285d839u), f32_from_bits(0x43ed6645u),
        f32_from_bits(0x43c941c8u), f32_from_bits(0x42b3ace3u)
    );
    auto path = std::move(pb).finish();
    assert(path.has_value());

    Stroke stroke;
    stroke.width = 164.683548f;

    assert(PathStroker::new_().stroke(*path, stroke, 1.0f).has_value());
}

static void test_cubic_stroker_one_off() {
    PathBuilder pb;
    pb.move_to(f32_from_bits(0x433f5370u), f32_from_bits(0x43d1f4b3u));
    pb.cubic_to(
        f32_from_bits(0x4331cb76u), f32_from_bits(0x43ea3340u),
        f32_from_bits(0x4388f498u), f32_from_bits(0x42f7f08du),
        f32_from_bits(0x43f1cd32u), f32_from_bits(0x42802ec1u)
    );
    auto path = std::move(pb).finish();
    assert(path.has_value());

    Stroke stroke;
    stroke.width = 42.835968f;

    assert(PathStroker::new_().stroke(*path, stroke, 1.0f).has_value());
}

int main() {
    test_auto_close();
    test_cubic_1();
    test_cubic_2();
    test_big();
    test_quad_stroker_one_off();
    test_cubic_stroker_one_off();
    std::cout << "stroker_tests: OK\n";
    return 0;
}
