// Port of read-fonts-0.47.0/src/tables/ltag.rs (+
// generated/generated_ltag.rs).
//
// The `ltag` table maps indices to BCP-47 language strings. `harfrust`'s AAT
// `trak`/`feat` code reads it when a table names a language; `usvg` never does,
// so this exists for the AAT port.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::ltag {

/// Port of `TagRange`: one string, as offset + length.
struct TagRange {
    uint16_t offset = 0;
    uint16_t length = 0;
};

/// Port of `Ltag`.
class Ltag {
public:
    /// Port of `Ltag::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("ltag");
    /// Port of `Ltag::MIN_SIZE`: version, flags, num_tags.
    static constexpr size_t MIN_SIZE = 12;

    static std::optional<Ltag> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Ltag ltag;
        ltag.data_ = data;
        return ltag;
    }

    uint32_t version() const { return *data_.read_u32(0); }
    uint32_t flags() const { return *data_.read_u32(4); }
    uint32_t num_tags() const { return *data_.read_u32(8); }

    /// Port of `Ltag::tag_range`: `tag_ranges()[index]`, provided the record
    /// and its string both fit. Each record is (offset: u16, length: u16).
    std::optional<TagRange> tag_range(uint32_t index) const {
        if (index >= num_tags()) return std::nullopt;
        const auto offset = data_.read_u16(12 + size_t(index) * 4);
        const auto length = data_.read_u16(12 + size_t(index) * 4 + 2);
        if (!offset.has_value() || !length.has_value()) return std::nullopt;
        return TagRange{*offset, *length};
    }

    /// Port of `Ltag::tag_indices`: (index, string) for every readable tag.
    ///
    /// C++ deviation: Rust returns a lazy iterator borrowing the table; the port
    /// materialises the pairs, which is what every caller does with them.
    std::vector<std::pair<uint32_t, std::string>> tag_indices() const {
        std::vector<std::pair<uint32_t, std::string>> out;
        for (uint32_t index = 0; index < num_tags(); ++index) {
            const auto range = tag_range(index);
            if (!range.has_value()) continue;
            const size_t start = range->offset;
            const size_t len = range->length;
            if (start + len > data_.len()) continue;
            const auto bytes = data_.bytes();
            out.emplace_back(index, std::string(reinterpret_cast<const char*>(bytes.data() + start), len));
        }
        return out;
    }

    /// Port of `Ltag::offset_data`: the table's own bytes, which `TagRange`
    /// offsets are relative to.
    [[nodiscard]] const FontData& offset_data() const { return data_; }

    /// Port of `Ltag::index_for_tag`.
    std::optional<uint32_t> index_for_tag(std::string_view tag) const {
        for (const auto& [index, value] : tag_indices()) {
            if (value == tag) return index;
        }
        return std::nullopt;
    }

private:
    FontData data_;
};

} // namespace read_fonts::tables::ltag
