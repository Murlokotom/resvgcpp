// Port of read-fonts-0.47.0/src/tables/post.rs (+\n// generated/generated_post.rs).
//
// `usvg` reads only the font-info header (`italic_angle`,
// `underline_position`, `underline_thickness`, `is_fixed_pitch`) through
// `StyleMetrics`. The version 2.0 glyph-name arrays are exposed as optional
// accessors so the same field offsets are validated, but nothing walks them.
#pragma once

#include <cstdint>
#include <optional>

#include "fixed.hpp"
#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts::tables::post {

/// Port of `Post`.
class Post {
public:
    /// Port of `Post::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("post");
    /// Port of `Post::MIN_SIZE`: version through `max_mem_type1`.
    static constexpr size_t MIN_SIZE = 32;

    static std::optional<Post> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Post post;
        post.data_ = data;
        return post;
    }

    /// 0x00010000, 0x00020000, 0x00025000 or 0x00030000.
    font_types::Version16Dot16 version() const {
        return font_types::Version16Dot16::from_bits(*data_.read_u32(0));
    }
    /// Italic angle in counter-clockwise degrees from the vertical.
    font_types::Fixed italic_angle() const {
        return font_types::Fixed::from_bits(int32_t(*data_.read_u32(4)));
    }
    /// Suggested distance of the top of the underline from the baseline.
    int16_t underline_position() const { return *data_.read_i16(8); }
    /// Suggested underline thickness.
    int16_t underline_thickness() const { return *data_.read_i16(10); }
    /// 0 for proportional, non-zero for monospaced.
    uint32_t is_fixed_pitch() const { return *data_.read_u32(12); }
    uint32_t min_mem_type42() const { return *data_.read_u32(16); }
    uint32_t max_mem_type42() const { return *data_.read_u32(20); }
    uint32_t min_mem_type1() const { return *data_.read_u32(24); }
    uint32_t max_mem_type1() const { return *data_.read_u32(28); }

    /// Port of `Post::num_glyphs`: present from version 2.0 on.
    std::optional<uint16_t> num_glyphs() const {
        if (!version().compatible(font_types::Version16Dot16::new_version(2, 0)))
            return std::nullopt;
        return data_.read_u16(32);
    }

private:
    FontData data_;
};

} // namespace read_fonts::tables::post
