// Port of fontdb-0.24.0/src/ttf_parser/name.rs

#include "ttf_parser/name.hpp"

namespace fontdb::ttf_parser {

namespace {
constexpr uint16_t WINDOWS_SYMBOL_ENCODING_ID = 0;
constexpr uint16_t WINDOWS_UNICODE_BMP_ENCODING_ID = 1;

bool is_unicode_encoding(PlatformId platform_id, uint16_t encoding_id) {
    switch (platform_id) {
        case PlatformId::Unicode: return true;
        case PlatformId::Windows:
            return encoding_id == WINDOWS_SYMBOL_ENCODING_ID ||
                   encoding_id == WINDOWS_UNICODE_BMP_ENCODING_ID;
        default: return false;
    }
}
} // namespace

bool name_is_unicode(const Name& n) {
    return is_unicode_encoding(n.platform_id, n.encoding_id);
}

Language name_language(const Name& n) {
    if (n.platform_id == PlatformId::Windows) return windows_language(n.language_id);
    if (n.platform_id == PlatformId::Macintosh && n.encoding_id == 0 && n.language_id == 0)
        return Language::English_UnitedStates;
    return Language::Unknown;
}

std::optional<Name> Names::get(uint16_t index) const {
    if (index >= len()) return std::nullopt;
    const size_t start = size_t(index) * 12;
    if (start + 12 > records_.size()) return std::nullopt;
    const auto* r = records_.data() + start;

    Name n;
    switch ((uint16_t(r[0]) << 8) | r[1]) {
        case 0: n.platform_id = PlatformId::Unicode; break;
        case 1: n.platform_id = PlatformId::Macintosh; break;
        case 2: n.platform_id = PlatformId::Iso; break;
        case 3: n.platform_id = PlatformId::Windows; break;
        case 4: n.platform_id = PlatformId::Custom; break;
        default: return std::nullopt;
    }
    n.encoding_id = uint16_t((uint16_t(r[2]) << 8) | r[3]);
    n.language_id = uint16_t((uint16_t(r[4]) << 8) | r[5]);
    n.name_id = uint16_t((uint16_t(r[6]) << 8) | r[7]);
    const uint16_t length = uint16_t((uint16_t(r[8]) << 8) | r[9]);
    const uint16_t name_offset = uint16_t((uint16_t(r[10]) << 8) | r[11]);

    const size_t name_start = name_offset;
    const size_t name_end = name_start + length;
    if (name_start > storage_.size() || name_end > storage_.size()) return std::nullopt;
    n.name = storage_.subspan(name_start, length);
    return n;
}

std::optional<Names> parse_name_table(std::span<const uint8_t> data) {
    // Port of `Table::parse`.
    constexpr uint16_t LANG_TAG_RECORD_SIZE = 4;

    Stream s(data);
    auto version = s.read_u16();
    if (!version) return std::nullopt;
    auto count = s.read_u16();
    if (!count) return std::nullopt;
    auto storage_offset_raw = s.read_u16();
    if (!storage_offset_raw) return std::nullopt;
    const size_t storage_offset = *storage_offset_raw;

    if (*version == 0) {
        // Do nothing.
    } else if (*version == 1) {
        auto lang_tag_count = s.read_u16();
        if (!lang_tag_count) return std::nullopt;
        const size_t lang_tag_len = size_t(*lang_tag_count) * LANG_TAG_RECORD_SIZE;
        s.advance(lang_tag_len); // langTagRecords
    } else {
        return std::nullopt; // Unsupported version.
    }

    const size_t records_len = size_t(*count) * 12;
    auto records = s.read_bytes(records_len);
    if (!records) return std::nullopt;

    if (s.offset() < storage_offset) s.advance(storage_offset - s.offset());

    auto storage = s.tail();
    if (!storage) return std::nullopt;

    return Names(*records, *storage);
}

} // namespace fontdb::ttf_parser
