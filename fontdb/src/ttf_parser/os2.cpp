// Port of fontdb-0.24.0/src/ttf_parser/os2.rs

#include "ttf_parser/os2.hpp"

#include "ttf_parser/parser.hpp"

namespace fontdb::ttf_parser {

namespace {
constexpr size_t WEIGHT_CLASS_OFFSET = 4;
constexpr size_t WIDTH_CLASS_OFFSET = 6;
constexpr size_t SELECTION_OFFSET = 62;
} // namespace

uint16_t width_to_number(Width w) {
    return static_cast<uint16_t>(w);
}

uint16_t OS2Table::weight_class() const {
    return Stream::read_at_u16(data_, WEIGHT_CLASS_OFFSET).value_or(0);
}

uint16_t OS2Table::fs_selection() const {
    return Stream::read_at_u16(data_, SELECTION_OFFSET).value_or(0);
}

Width OS2Table::width() const {
    switch (Stream::read_at_u16(data_, WIDTH_CLASS_OFFSET).value_or(0)) {
        case 1: return Width::UltraCondensed;
        case 2: return Width::ExtraCondensed;
        case 3: return Width::Condensed;
        case 4: return Width::SemiCondensed;
        case 5: return Width::Normal;
        case 6: return Width::SemiExpanded;
        case 7: return Width::Expanded;
        case 8: return Width::ExtraExpanded;
        case 9: return Width::UltraExpanded;
        default: return Width::Normal;
    }
}

Style OS2Table::style() const {
    // Port of `SelectionFlags`.
    const uint16_t flags = fs_selection();
    const bool italic = (flags & (1u << 0)) != 0;
    const bool oblique = (flags & (1u << 9)) != 0;

    if (italic) return Style::Italic;
    if (version >= 4 && oblique) return Style::Oblique;
    return Style::Normal;
}

std::optional<OS2Table> OS2Table::parse(std::span<const uint8_t> data) {
    auto version = Stream::read_at_u16(data, 0);
    if (!version) return std::nullopt;

    // Port of the version->table_len table. The exact length is not enforced
    // (matching Rust: some fonts pad the table record length).
    size_t table_len = 0;
    switch (*version) {
        case 0: table_len = 78; break;
        case 1: table_len = 86; break;
        case 2: table_len = 96; break;
        case 3: table_len = 96; break;
        case 4: table_len = 96; break;
        case 5: table_len = 100; break;
        default: return std::nullopt;
    }
    if (data.size() < table_len) return std::nullopt;

    OS2Table t;
    t.version = uint8_t(*version);
    t.data_ = data;
    return t;
}

} // namespace fontdb::ttf_parser
