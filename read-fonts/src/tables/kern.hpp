// Port of read-fonts-0.47.0/src/tables/kern.rs (+ generated_kern.rs).
//
// `kern` has two encodings that share one tag: the OpenType one (version 0, 16-bit
// fields) and the Apple AAT one (version 1.0, 32-bit lengths). Both are handled,
// because a font may ship either and the first u16 says which.
//
// `kerx`'s pair lookup is used by subtable format 0, so it lives in `kerx.hpp`
// and this file includes it, matching upstream's `pub use`.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "tables/kerx.hpp"
#include "types.hpp"

namespace read_fonts::tables::kern {

/// The format of a `kern` subtable, after the version check.
enum class SubtableFormat : uint8_t { Format0 = 0, Format1 = 1, Format2 = 2, Format3 = 3 };

/// Which encoding the table uses.
enum class Encoding { Ot, Aat };

/// Port of `Subtable0`: a sorted list of glyph pairs.
struct Subtable0 {
    /// Port of `Subtable0::n_pairs`.
    uint16_t n_pairs = 0;
    /// The pairs, sorted by `(left, right)`.
    std::vector<kerx::Subtable0Pair> pairs;

    /// Port of `Subtable0::kerning`.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        return kerx::pair_kerning(pairs, left, right);
    }
};

/// Port of `Subtable2`: class-based kerning.
struct Subtable2 {
    FontData data;
    size_t header_len = 0;
    /// Port of `Subtable2ClassTable`: a glyph run and its per-glyph offsets.
    struct ClassTable {
        uint16_t first_glyph = 0;
        std::vector<uint16_t> offsets;

        std::optional<uint16_t> value(uint32_t glyph) const {
            if (glyph < first_glyph) return std::nullopt;
            const size_t index = glyph - first_glyph;
            if (index >= offsets.size()) return std::nullopt;
            return offsets[index];
        }
    };
    ClassTable left_offset_table;
    ClassTable right_offset_table;
    size_t array_offset = 0;
    SubtableFormat format = SubtableFormat::Format2;

    /// Port of `Subtable2::kerning`.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        const size_t left_offset = left_offset_table.value(left).value_or(0);
        const size_t right_offset = right_offset_table.value(right).value_or(0);
        // The left class values are pre-multiplied by the row width and offset
        // from the table start; the right ones by the value size.
        if (left_offset < header_len) return std::nullopt;
        const size_t base = left_offset - header_len;
        // HarfBuzz guards against an offset before the array base.
        if (base < array_offset) return std::nullopt;
        const auto value = data.read_i16(base + right_offset);
        return value.has_value() ? std::optional<int32_t>(int32_t(*value)) : std::nullopt;
    }
};

/// Port of `Subtable3`: class-by-class matrices.
struct Subtable3 {
    uint16_t glyph_count = 0;
    uint8_t kern_value_count = 0;
    uint8_t left_class_count = 0;
    uint8_t right_class_count = 0;
    uint8_t flags = 0;
    std::vector<uint16_t> left_class;
    std::vector<uint16_t> right_class;
    std::vector<uint8_t> kern_index;
    std::vector<int16_t> kern_value;

    /// Port of `Subtable3::kerning`.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        if (left >= left_class.size() || right >= right_class.size()) return std::nullopt;
        const size_t lc = left_class[left];
        const size_t rc = right_class[right];
        const size_t index = lc * right_class_count + rc;
        if (index >= kern_index.size()) return std::nullopt;
        const size_t value_index = kern_index[index];
        if (value_index >= kern_value.size()) return std::nullopt;
        return int32_t(kern_value[value_index]);
    }
};

/// Port of `SubtableKind`: one parsed subtable.
struct Subtable {
    bool is_aat = false;
    /// The header fields every subtable has.
    uint16_t coverage = 0;
    uint16_t format = 0;
    /// The subtable body, one of the four formats.
    std::optional<Subtable0> format0;
    std::optional<Subtable2> format2;
    std::optional<Subtable3> format3;
    /// Format 1 is a state table, read by the AAT engine rather than here.
    FontData state_table_data;

    /// Port of `Subtable::is_vertical`.
    [[nodiscard]] bool is_vertical() const {
        return is_aat ? (coverage & 0x8000) != 0 : (coverage & (1 << 0)) == 0;
    }
    /// Port of `Subtable::is_horizontal`.
    [[nodiscard]] bool is_horizontal() const { return !is_vertical(); }
    /// Port of `Subtable::is_cross_stream`.
    [[nodiscard]] bool is_cross_stream() const {
        return is_aat ? (coverage & 0x4000) != 0 : (coverage & (1 << 2)) != 0;
    }
    /// Port of `Subtable::is_state_machine`.
    [[nodiscard]] bool is_state_machine() const { return format == 1; }

    /// Port of the format-specific `kerning` dispatch.
    std::optional<int32_t> kerning(uint32_t left, uint32_t right) const {
        if (format0.has_value()) return format0->kerning(left, right);
        if (format2.has_value()) return format2->kerning(left, right);
        if (format3.has_value()) return format3->kerning(left, right);
        return std::nullopt;
    }
};

/// Port of `Kern`: the table, which may be either encoding.
class Kern {
public:
    /// Port of `Kern::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("kern");

    /// Port of `Kern::read_with_args`: the first u16 distinguishes the two
    /// encodings (OT version 0, AAT 1.0 whose high word is 1).
    static std::optional<Kern> read(const FontData& data) {
        const auto first = data.read_u16(0);
        if (!first.has_value()) return std::nullopt;
        Kern kern;
        kern.data_ = data;
        kern.encoding_ = *first == 0 ? Encoding::Ot : Encoding::Aat;
        return kern;
    }

    [[nodiscard]] Encoding encoding() const { return encoding_; }

    /// Port of `Kern::subtables`.
    std::vector<Subtable> subtables() const {
        std::vector<Subtable> out;
        const bool aat = encoding_ == Encoding::Aat;
        // OT: version(u16), n_tables(u16) then the subtables.
        // AAT: version(u32 as MajorMinor), n_tables(u32).
        const size_t header = aat ? 8 : 4;
        uint32_t n_tables = 0;
        if (aat) {
            n_tables = data_.read_u32(4).value_or(0);
        } else {
            n_tables = data_.read_u16(2).value_or(0);
        }

        size_t at = header;
        for (uint32_t i = 0; i < n_tables; ++i) {
            if (at >= data_.len()) break;
            size_t len = 0;
            if (aat) {
                len = data_.read_u32(at).value_or(0);
            } else if (i + 1 == n_tables) {
                // Some fonts let the last OT subtable run to the end of the
                // table to get around the 16-bit length limit.
                len = data_.len() - at;
            } else {
                len = data_.read_u16(at + 2).value_or(0);
            }
            if (len == 0) break;
            if (at + len > data_.len()) len = data_.len() - at;

            const auto piece = data_.slice(at, at + len);
            if (!piece.has_value()) break;
            auto sub = read_subtable(*piece, aat);
            if (sub.has_value()) out.push_back(*sub);
            at += len;
        }
        return out;
    }

private:
    /// Port of `Subtable::read_with_args` plus `Subtable::kind`.
    static std::optional<Subtable> read_subtable(const FontData& data, bool aat) {
        Subtable out;
        out.is_aat = aat;
        size_t header = 0;
        if (aat) {
            // length(u32), coverage(u16), tuple_index(u16)
            const auto coverage = data.read_u16(4);
            const auto tuple_index = data.read_u16(6);
            if (!coverage.has_value() || !tuple_index.has_value()) return std::nullopt;
            out.coverage = *coverage;
            out.format = uint16_t(*coverage & 0xFF);
            (void)tuple_index;
            header = 8;
        } else {
            // version(u16), length(u16), coverage(u16)
            const auto coverage = data.read_u16(4);
            if (!coverage.has_value()) return std::nullopt;
            out.coverage = *coverage;
            out.format = uint16_t((*coverage & 0xFF00) >> 8);
            header = 6;
        }

        const FontData body =
            data.slice(header, data.len()).value_or(FontData{});
        switch (out.format) {
            case 0: {
                Subtable0 s0;
                s0.n_pairs = body.read_u16(0).value_or(0);
                // n_pairs, search_range, entry_selector, range_shift then pairs.
                for (uint16_t i = 0; i < s0.n_pairs; ++i) {
                    const size_t p = 8 + size_t(i) * 6;
                    const auto left = body.read_u16(p);
                    const auto right = body.read_u16(p + 2);
                    const auto value = body.read_i16(p + 4);
                    if (!left.has_value() || !right.has_value() || !value.has_value()) break;
                    s0.pairs.push_back(kerx::Subtable0Pair{*left, *right, *value});
                }
                out.format0 = std::move(s0);
                break;
            }
            case 1:
                out.state_table_data = body;
                break;
            case 2: {
                Subtable2 s2;
                s2.data = body;
                s2.header_len = header;
                // rowWidth is skipped; the three offsets are from the subtable
                // start, so subtract the header length.
                const auto row_width = body.read_u16(0);
                const auto left_off = body.read_u16(2);
                const auto right_off = body.read_u16(4);
                const auto array_off = body.read_u16(6);
                if (!row_width.has_value() || !left_off.has_value() || !right_off.has_value() ||
                    !array_off.has_value()) {
                    return std::nullopt;
                }
                if (*left_off < header || *right_off < header || *array_off < header) {
                    return std::nullopt;
                }
                s2.array_offset = *array_off - header;
                s2.left_offset_table = read_class_table(body, *left_off - header);
                s2.right_offset_table = read_class_table(body, *right_off - header);
                out.format2 = std::move(s2);
                break;
            }
            case 3: {
                Subtable3 s3;
                s3.glyph_count = body.read_u16(0).value_or(0);
                s3.kern_value_count = uint8_t(body.read_u16(2).value_or(0) & 0xFF);
                s3.left_class_count = uint8_t(body.read_u16(4).value_or(0) & 0xFF);
                s3.right_class_count = uint8_t(body.read_u16(6).value_or(0) & 0xFF);
                s3.flags = uint8_t(body.read_u16(8).value_or(0) & 0xFF);
                size_t at = 10;
                for (uint16_t i = 0; i < s3.glyph_count; ++i) {
                    const auto v = body.read_u16(at + size_t(i) * 2);
                    if (!v.has_value()) break;
                    s3.left_class.push_back(*v);
                }
                at += size_t(s3.glyph_count) * 2;
                for (uint16_t i = 0; i < s3.glyph_count; ++i) {
                    const auto v = body.read_u16(at + size_t(i) * 2);
                    if (!v.has_value()) break;
                    s3.right_class.push_back(*v);
                }
                at += size_t(s3.glyph_count) * 2;
                const size_t indices = size_t(s3.left_class_count) * s3.right_class_count;
                for (size_t i = 0; i < indices; ++i) {
                    const auto v = body.read_u16(at + i * 2);
                    if (!v.has_value()) break;
                    s3.kern_index.push_back(uint8_t(*v & 0xFF));
                }
                at += indices * 2;
                for (uint8_t i = 0; i < s3.kern_value_count; ++i) {
                    const auto v = body.read_i16(at + size_t(i) * 2);
                    if (!v.has_value()) break;
                    s3.kern_value.push_back(*v);
                }
                out.format3 = std::move(s3);
                break;
            }
            default:
                return std::nullopt;
        }
        return out;
    }

    /// Port of `Subtable2ClassTable::read`.
    static Subtable2::ClassTable read_class_table(const FontData& data, size_t offset) {
        Subtable2::ClassTable out;
        const auto first = data.read_u16(offset);
        const auto count = data.read_u16(offset + 2);
        if (!first.has_value() || !count.has_value()) return out;
        out.first_glyph = *first;
        out.offsets.reserve(*count);
        for (uint16_t i = 0; i < *count; ++i) {
            const auto v = data.read_u16(offset + 4 + size_t(i) * 2);
            if (!v.has_value()) break;
            out.offsets.push_back(*v);
        }
        return out;
    }

    FontData data_;
    Encoding encoding_ = Encoding::Ot;
};

} // namespace read_fonts::tables::kern
