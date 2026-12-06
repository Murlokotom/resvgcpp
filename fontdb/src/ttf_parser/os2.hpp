// Port of fontdb-0.24.0/src/ttf_parser/os2.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace fontdb::ttf_parser {

/// Port of `ttf_parser::os2::Weight`.
struct Weight {
    uint16_t value = 400;
    uint16_t to_number() const { return value; }
    bool operator==(const Weight& o) const = default;

    static constexpr Weight from_number(uint16_t v) { return {v}; }
};

/// Port of `ttf_parser::os2::Width` (aliased as fontdb's `Stretch`).
enum class Width {
    UltraCondensed = 1,
    ExtraCondensed = 2,
    Condensed = 3,
    SemiCondensed = 4,
    Normal = 5,
    SemiExpanded = 6,
    Expanded = 7,
    ExtraExpanded = 8,
    UltraExpanded = 9,
};

uint16_t width_to_number(Width w);

/// Port of `ttf_parser::os2::Style`.
enum class Style { Normal, Italic, Oblique };

/// Port of `ttf_parser::os2::Table`.
///
/// Holds the raw table bytes; only `weight`, `width` and `style` are needed.
class OS2Table {
public:
    uint8_t version = 0;

    uint16_t weight_class() const;
    Weight weight() const { return Weight::from_number(weight_class()); }
    Width width() const;
    Style style() const;

    /// Port of `Table::parse`.
    static std::optional<OS2Table> parse(std::span<const uint8_t> data);

private:
    std::span<const uint8_t> data_;
    uint16_t fs_selection() const;
};

} // namespace fontdb::ttf_parser
