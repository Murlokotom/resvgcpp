// Port of read-fonts-0.47.0/src/tables/glyf/outline/path.rs
//
// The contour walk and the implied-midpoint rules are the reason glyph
// outlines match harfbuzz/FreeType byte for byte, so this is a faithful
// transcription.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "tables/glyf.hpp"

namespace read_fonts::tables::glyf::outline {

/// Port of `PathContourStart`.
enum class PathContourStart {
    /// What FreeType and HarfBuzz do (the `DrawOptions::default()`).
    ScanBackward,
    ScanForward,
};

/// Port of the `PathSink` trait used by `outline_to_path`.
class PathSink {
public:
    virtual ~PathSink() = default;
    virtual void move_to(float x, float y) = 0;
    virtual void line_to(float x, float y) = 0;
    virtual void quad_to(float cx0, float cy0, float x, float y) = 0;
    virtual void curve_to(float cx0, float cy0, float cx1, float cy1, float x, float y) = 0;
    virtual void close() = 0;
};

/// Port of `tables::glyf::midpoint_i32`: `a.wrapping_add(b) / 2`, i.e. the
/// signed sum halved with round-toward-zero. The old port shifted the unsigned
/// sum instead, which differs for odd negative values.
inline int32_t midpoint_i32(int32_t a, int32_t b) {
    const int32_t sum = int32_t(uint32_t(a) + uint32_t(b));
    return sum / 2;
}

/// Port of `outline_to_path`.
///
/// `points` and `flags` must be the glyph's points plus its four phantom
/// points; `contours` are the end points. Returns `false` when the data does
/// not describe a path, leaving whatever was already emitted on the sink.
bool outline_to_path(std::span<const types::Point<int32_t>> points,
                     std::span<const PointFlags> flags,
                     std::span<const uint16_t> contours,
                     PathContourStart start,
                     PathSink& sink);

} // namespace read_fonts::tables::glyf::outline
