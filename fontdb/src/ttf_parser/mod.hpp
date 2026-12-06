// Port of fontdb-0.24.0/src/ttf_parser/mod.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "language.hpp"
#include "name.hpp"
#include "os2.hpp"
#include "parser.hpp"

namespace fontdb::ttf_parser {

/// Port of `ttf_parser::Magic`.
enum class Magic { TrueType, OpenType, FontCollection };

/// Port of `ttf_parser::RawFace` (table records only).
class RawFace {
public:
    std::span<const uint8_t> data;

    /// Port of `RawFace::parse`.
    static std::optional<RawFace> parse(std::span<const uint8_t> font_data, uint32_t index);

    /// Port of `RawFace::table`. Returns the raw table bytes.
    std::optional<std::span<const uint8_t>> table(Tag tag) const;

private:
    struct TableRecord {
        Tag tag;
        uint32_t offset;
        uint32_t length;
    };
    std::vector<TableRecord> records_;
};

/// Port of `ttf_parser::fonts_in_collection`.
std::optional<uint32_t> fonts_in_collection(std::span<const uint8_t> data);

} // namespace fontdb::ttf_parser
