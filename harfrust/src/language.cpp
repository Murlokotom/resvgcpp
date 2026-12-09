// Port of harfrust-0.16.1/src/language.rs, the part that needs the
// OpenType-language reverse table: `Language::from_tag`.
//
// The table is 461 entries generated from HarfBuzz; see `tag_reverse.hpp`.

#include "language.hpp"

#include <array>
#include <cstdint>

#include "tag.hpp"
#include "tag_reverse.hpp"

namespace harfrust {

std::optional<Language> Language::from_tag(uint32_t tag) {
    if (tag == tag_from_bytes('d', 'f', 'l', 't').value) return std::nullopt;

    const std::array<char, 5> bytes = Tag(tag).to_be_bytes();

    // `binary_search_by_key(&bytes, |(candidate, _)| *candidate)`.
    size_t lo = 0;
    size_t hi = std::size(tag_reverse::OT_LANGUAGES_REVERSE);
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const auto& entry = tag_reverse::OT_LANGUAGES_REVERSE[mid];
        const int cmp = compare4(entry.tag, bytes);
        if (cmp < 0) {
            lo = mid + 1;
        } else if (cmp > 0) {
            hi = mid;
        } else {
            return Language::new_(entry.language);
        }
    }

    // Not in the table: build `xxx-x-hbot-<8 hex digits>`.
    std::string language;
    language.reserve(20);
    const auto is_alpha = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    };
    if (is_alpha(bytes[0]) && is_alpha(bytes[1]) && is_alpha(bytes[2]) && bytes[3] == ' ') {
        for (int i = 0; i < 3; ++i) {
            const char c = bytes[size_t(i)];
            language.push_back(char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
        }
        language.push_back('-');
    }
    language += "x-hbot-";
    static constexpr char HEX[] = "0123456789abcdef";
    for (int i = 0; i < 4; ++i) {
        const auto byte = static_cast<uint8_t>(bytes[size_t(i)]);
        language.push_back(HEX[byte >> 4]);
        language.push_back(HEX[byte & 0x0F]);
    }
    return Language::new_(language);
}

} // namespace harfrust
