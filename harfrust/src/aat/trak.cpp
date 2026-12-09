// Port of harfrust-0.16.1/src/aat/trak.rs
//
// Tracking is per-size letter spacing: the font gives a table of point sizes and,
// for each track value, a value per size. Both lookups interpolate between the
// two surrounding entries, and both stay in `f32` until the single scale at the
// end - rounding early loses the fractional part HarfBuzz keeps.

#include "aat/trak.hpp"

#include <cfloat>
#include <cmath>
#include <optional>
#include <vector>

#include "buffer.hpp"
#include "saturating.hpp"
#include "scale.hpp"
#include "tables/trak.hpp"

namespace harfrust::aat {

namespace {

using read_fonts::tables::trak::TrackData;
using read_fonts::tables::trak::TrackTableEntry;
using read_fonts::tables::trak::Trak;

/// Port of `Fixed::to_f32`: `bits as f32 * (1.0 / 65536.0)`.
float fixed_to_f32(int32_t bits) {
    constexpr float SCALE_FACTOR = 1.0f / 65536.0f;
    return float(bits) * SCALE_FACTOR;
}

/// Port of `f32::midpoint`.
///
/// Rust's implementation on x86_64 is `((self as f64 + other as f64) * 0.5) as
/// f32`, which differs from `(a + b) * 0.5` in `f32` when the sum overflows or
/// rounds; the interpolation results depend on the extra precision.
float midpoint(float a, float b) {
    return float((double(a) + double(b)) * 0.5);
}

/// Port of `TrackEntryExt::get_value`: the value for `ptem`, interpolated
/// between the two sizes that bracket it.
float get_value(const TrackTableEntry& entry, float ptem, const std::vector<int32_t>& sizes,
                const std::vector<int16_t>& values) {
    (void)entry;
    const size_t n = std::min(sizes.size(), values.size());
    if (n == 0) return 0.0f;

    for (size_t i = 0; i < n; ++i) {
        const float size_pt = fixed_to_f32(sizes[i]);
        if (size_pt >= ptem) {
            if (i == 0) return float(values[0]);

            const float s0 = fixed_to_f32(sizes[i - 1]);
            const float s1 = size_pt;
            const float v0 = float(values[i - 1]);
            const float v1 = float(values[i]);

            if (std::fabs(s1 - s0) < FLT_EPSILON) return midpoint(v0, v1);

            const float t = (ptem - s0) / (s1 - s0);
            return v0 + t * (v1 - v0);
        }
    }

    // Past the largest size: hold the last value.
    return float(values[n - 1]);
}

/// Port of `TrackDataExt::get_tracking`.
float get_tracking(const TrackData& table, const read_fonts::FontData& data, float ptem,
                   float track) {
    const auto sizes = table.size_table(data);
    if (!sizes.has_value() || sizes->empty()) return 0.0f;

    const auto tracks = table.track_table(data);
    if (tracks.empty()) return 0.0f;

    const auto get = [&](const TrackTableEntry& entry) -> float {
        const auto values = table.per_size_values(data, entry);
        // A record whose values do not fit contributes 0, not a partial array.
        if (!values.has_value()) return 0.0f;
        return get_value(entry, ptem, *sizes, *values);
    };

    if (tracks.size() == 1) return get(tracks.front());

    size_t i = 0;
    size_t j = tracks.size() - 1;

    const auto track_of = [&](size_t k) { return fixed_to_f32(tracks[k].track); };

    while (i + 1 < tracks.size() && track_of(i + 1) <= track) ++i;
    while (j > 0 && track_of(j - 1) >= track) --j;

    if (i == j) return get(tracks[i]);

    const float t0 = track_of(i);
    const float t1 = track_of(j);
    const float a = get(tracks[i]);
    const float b = get(tracks[j]);

    // HarfBuzz treats an exact duplicate track as the midpoint.
    if (t0 == t1) return midpoint(a, b);

    const float interp = (track - t0) / (t1 - t0);
    return a + interp * (b - a);
}

/// Port of `TrakExt::get_h_tracking`.
float get_h_tracking(const Trak& trak, float ptem, float track) {
    const auto horiz = trak.horiz();
    return horiz.has_value() ? get_tracking(*horiz, trak.offset_data(), ptem, track) : 0.0f;
}

/// Port of `TrakExt::get_v_tracking`.
float get_v_tracking(const Trak& trak, float ptem, float track) {
    const auto vert = trak.vert();
    return vert.has_value() ? get_tracking(*vert, trak.offset_data(), ptem, track) : 0.0f;
}

} // namespace

void apply_trak(const ShapePlan& /*plan*/, const LayoutData& layout, Scale scale,
                std::optional<float> point_size, Buffer& buffer) {
    if (layout.aat == nullptr || !layout.aat->trak().has_value()) return;

    const auto& trak = *layout.aat->trak();

    float ptem = point_size.value_or(0.0f);
    if (ptem <= 0.0f) ptem = 12.0f;  // CoreText's fallback

    if (!buffer.have_positions()) buffer.clear_positions();

    const bool horizontal = is_horizontal(buffer.direction());
    const int32_t advance_to_add = horizontal
                                       ? scale.scale_x_f(get_h_tracking(trak, ptem, 0.0f))
                                       : scale.scale_y_f(get_v_tracking(trak, ptem, 0.0f));

    // `foreach_grapheme!`: one adjustment per grapheme cluster, applied to the
    // first glyph of each.
    const auto grapheme_group = [](const GlyphInfo& /*a*/, const GlyphInfo& b) {
        return b.is_continuation();
    };
    const size_t count = buffer.len();
    size_t start = 0;
    size_t end = count > 0 ? buffer.group_end(0, grapheme_group) : 0;
    while (start < count) {
        auto& positions = buffer.glyph_positions_mut();
        if (start < positions.size()) {
            if (horizontal) {
                positions[start].x_advance =
                    saturating_add_i32(positions[start].x_advance, advance_to_add);
            } else {
                positions[start].y_advance =
                    saturating_sub_i32(positions[start].y_advance, advance_to_add);
            }
        }
        start = end;
        end = buffer.group_end(start, grapheme_group);
    }
}

} // namespace harfrust::aat
