// Port of read-fonts-0.47.0/src/tables/cblc.rs + cbdt.rs, restricted to what
// `skrifa::bitmap` reads for CBDT/CBLC fonts.
//
// `NotoColorEmoji.ttf` (the only bitmap font in the corpus) uses exactly one
// CBLC size with 22 index subtables of index format 1 and image format 17
// (small metrics + PNG data). All five index formats and formats 17/18/19 are
// ported, so the module is not limited to that one shape.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"

namespace read_fonts {

/// Port of `SmallGlyphMetrics`.
struct SmallGlyphMetrics {
    uint8_t height = 0;
    uint8_t width = 0;
    int8_t bearing_x = 0;
    int8_t bearing_y = 0;
    uint8_t advance = 0;
};

/// Port of `BigGlyphMetrics`.
struct BigGlyphMetrics {
    uint8_t height = 0;
    uint8_t width = 0;
    int8_t hori_bearing_x = 0;
    int8_t hori_bearing_y = 0;
    uint8_t hori_advance = 0;
    int8_t vert_bearing_x = 0;
    int8_t vert_bearing_y = 0;
    uint8_t vert_advance = 0;
};

/// Port of `BitmapMetrics`.
struct BitmapMetrics {
    bool is_big = false;
    SmallGlyphMetrics small{};
    BigGlyphMetrics big{};
};

/// Port of `BitmapDataFormat`.
enum class BitmapDataFormat { BitAligned, ByteAligned, Png };

/// Port of `BitmapContent`.
struct BitmapContent {
    enum class Kind { Data, Composite };
    Kind kind = Kind::Data;
    BitmapDataFormat format = BitmapDataFormat::ByteAligned;
    /// The image bytes, into the font data (valid while the data outlives it).
    const uint8_t* data = nullptr;
    size_t len = 0;
};

/// Port of `BitmapData`.
struct BitmapData {
    BitmapMetrics metrics;
    BitmapContent content;
};

/// Port of `BitmapLocation`.
struct BitmapLocation {
    uint16_t format = 0;
    size_t data_offset = 0;
    size_t data_size = 0;
    uint8_t bit_depth = 0;
    std::optional<BigGlyphMetrics> metrics;
};

/// Port of `BitmapSize` (a CBLC/EBLC record).
struct BitmapSize {
    uint32_t index_subtable_list_offset = 0;
    uint32_t index_subtable_list_size = 0;
    uint32_t number_of_index_subtables = 0;
    uint16_t start_glyph_index = 0;
    uint16_t end_glyph_index = 0;
    uint8_t ppem_x = 0;
    uint8_t ppem_y = 0;
    uint8_t bit_depth = 0;

    /// Port of `BitmapSize::location`.
    std::optional<BitmapLocation> location(const FontData& offset_data, uint32_t glyph_id,
                                           const FontData& parent) const;

    /// Port of `BitmapSize::index_subtable_list`: bounds by the parent table, like
    /// FreeType does (the declared size is ignored).
    std::optional<FontData> index_subtable_list(const FontData& offset_data,
                                                const FontData& parent) const;
};

/// Port of `Cblc`: the color bitmap location table.
class Cblc {
public:
    /// Parses the table and records its size records.
    static std::optional<Cblc> read(FontData data);

    const std::vector<BitmapSize>& bitmap_sizes() const { return sizes_; }
    const FontData& offset_data() const { return data_; }

private:
    FontData data_;
    std::vector<BitmapSize> sizes_;
};

/// Port of `Cbdt::data`.
std::optional<BitmapData> cbdt_data(const FontData& cbdt, const BitmapLocation& location);

} // namespace read_fonts
