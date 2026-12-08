// HarfBuzz-backed shaping shim, the C++ analogue of `harfrust`.
//
// `usvg` reaches shaping through five calls: `ShaperFont::new(font)`,
// `Buffer::new` / `push_str` / `set_direction` / `guess_segment_properties`
// (`script()` / `language()`), `ShapePlanKey`+`ShapePlan` (plan reuse), and
// `harfrust::shape`. `harfrust` is a Rust reimplementation of HarfBuzz that
// states "Matches HarfBuzz 15.2.0", and this port links the system HarfBuzz
// 15.2.0 exactly as zlib is linked for svgz.
//
// The one non-obvious setting: `harfrust` shapes in **font units**.
// `ShaperFont::new` leaves `Scale::default()` (`x_mult = 1 << 16`), which is
// HarfBuzz's identity scale. Setting `hb_font_set_scale(font, upem, upem)`
// reproduces it (`mult_from_scale(upem, upem) == 1 << 16`), so every advance,
// offset and position below is in font units, exactly like `harfrust`.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if defined(RESVGCPP_HARFRUST_PORTED)
// The in-tree port's own types. `usvg` names the same things it always did
// (`harfrust::Font`, `harfrust::ShaperFont`, `harfrust::Buffer`, `shape`), but
// they are the port's, not the shim's. `Font` and the `ShaperFont` constructor
// that takes one live in `font.hpp`; the rest are the port's own headers.
#include "buffer.hpp"
#include "feature.hpp"
#include "font.hpp"
#include "plan.hpp"
#include "script.hpp"
#include "shape.hpp"
#include "shaper_font.hpp"
#include "tag.hpp"

#else

namespace harfrust {

/// Port of `harfrust::Tag` for the parts `usvg` touches.
using Tag = uint32_t;

/// Port of `Tag::new` (`b"smcp"` -> 0x736D6370).
constexpr Tag tag_from_bytes(char a, char b, char c, char d) {
    return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) |
           (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
}

/// Port of `Direction`.
enum class Direction { Invalid, LeftToRight, RightToLeft, TopToBottom, BottomToTop };

/// Port of `Feature` (a tag, a value and an optional range).
struct Feature {
    /// Port of `Feature::GLOBAL_START`.
    static constexpr uint32_t GLOBAL_START = 0;
    /// Port of `Feature::GLOBAL_END`.
    static constexpr uint32_t GLOBAL_END = UINT32_MAX;

    Tag tag = 0;
    uint32_t value = 1;
    uint32_t start = GLOBAL_START;
    uint32_t end = GLOBAL_END;

    /// Port of `Feature::new(tag, value, range)`.
    static Feature new_(Tag tag, uint32_t value, uint32_t start = GLOBAL_START,
                        uint32_t end = GLOBAL_END) {
        return Feature{tag, value, start, end};
    }
};

/// Port of `harfrust::Font` (an owned `skrifa::Font`), represented here as the
/// face's bytes plus its face index: HarfBuzz needs the raw data anyway, and
/// this is what `LoadedFont` already stores.
struct Font {
    /// The SFNT bytes.
    const std::vector<uint8_t>* data = nullptr;
    /// The face index within a collection.
    uint32_t index = 0;
};

/// Port of `ShaperFont`: a font prepared for shaping at font units.
class ShaperFont {
public:
    /// Port of `ShaperFont::new`.
    explicit ShaperFont(const Font& font);
    ~ShaperFont();
    ShaperFont(const ShaperFont&) = delete;
    ShaperFont& operator=(const ShaperFont&) = delete;
    ShaperFont(ShaperFont&& other) noexcept;
    ShaperFont& operator=(ShaperFont&& other) noexcept;

    /// The underlying HarfBuzz font (an opaque `hb_font_t*`).
    void* hb_font() const { return font_; }

private:
    void* blob_ = nullptr;
    void* face_ = nullptr;
    void* font_ = nullptr;
};

/// Port of `GlyphInfo`.
struct GlyphInfo {
    uint32_t glyph_id = 0;
    uint32_t cluster = 0;
};

/// Port of `GlyphPosition`.
struct GlyphPosition {
    int32_t x_advance = 0;
    int32_t y_advance = 0;
    int32_t x_offset = 0;
    int32_t y_offset = 0;
};

/// Port of `Buffer`.
class Buffer {
public:
    Buffer();
    ~Buffer();
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;

    /// Port of `Buffer::push_str`.
    void push_str(std::string_view text);
    /// Port of `Buffer::set_direction`.
    void set_direction(Direction dir);
    /// Port of `Buffer::guess_segment_properties`.
    void guess_segment_properties();

    /// Port of `Buffer::script()`.
    uint32_t script() const;
    /// Port of `Buffer::language()`.
    std::string language() const;
    /// Port of `Buffer::len`.
    size_t len() const;
    /// Port of `Buffer::glyph_infos`.
    std::vector<GlyphInfo> glyph_infos() const;
    /// Port of `Buffer::glyph_positions`.
    std::vector<GlyphPosition> glyph_positions() const;

    void* hb_buffer() const { return buffer_; }

private:
    void* buffer_ = nullptr;
    /// Byte length pushed so far, used as the cluster base of the next
    /// `push_str`, so appended runs keep monotone byte clusters.
    size_t pushed_bytes_ = 0;
};

/// Port of `ShapePlan`: HarfBuzz caches its own plans internally, so this just
/// records the properties a plan was built for, which is what `ShapePlanKey`
/// compares against.
struct ShapePlan {
    Direction direction = Direction::Invalid;
    uint32_t script = 0;
    std::string language;
    std::vector<Feature> user_features;
};

/// Port of `ShapePlanKey`.
struct ShapePlanKey {
    Direction direction = Direction::Invalid;
    uint32_t script = 0;
    std::string language;
    std::vector<Feature> features;

    /// Port of `ShapePlanKey::new`.
    static ShapePlanKey new_(const Font& font, uint32_t script, Direction direction);
    /// Port of `ShapePlanKey::language`.
    ShapePlanKey& set_language(std::string lang) {
        language = std::move(lang);
        return *this;
    }
    /// Port of `ShapePlanKey::features`.
    ShapePlanKey& set_features(std::vector<Feature> f) {
        features = std::move(f);
        return *this;
    }
    /// Port of `ShapePlanKey::matches`.
    bool matches(const ShapePlan& plan) const;
};

/// Port of `ShapeOptions`.
struct ShapeOptions {
    const ShapePlan* plan = nullptr;
    std::optional<float> point_size;
    const std::vector<Feature>* features = nullptr;

    /// Port of `ShapeOptions::new`.
    static ShapeOptions new_() { return ShapeOptions{}; }
    ShapeOptions& set_plan(const ShapePlan* p) {
        plan = p;
        return *this;
    }
    ShapeOptions& set_features(const std::vector<Feature>* f) {
        features = f;
        return *this;
    }
};

/// Port of `ShapeError`.
enum class ShapeError { None, AlreadyShaped, DirectionUnset };

/// Port of `harfrust::shape`.
ShapeError shape(const ShaperFont& font, Buffer& buffer, const ShapeOptions& options);

} // namespace harfrust

#endif // RESVGCPP_HARFRUST_PORTED
