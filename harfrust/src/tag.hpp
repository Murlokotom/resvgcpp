// Port of harfrust-0.16.1/src/tag.rs
//
// A tag is an OpenType four-character code, kept as a big-endian u32 exactly as
// Rust does, so that constants like `b"smcp"` have the same numeric value on
// both sides and features compare bit for bit.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace harfrust {

struct Script;
class Language;

/// Port of `harfrust::Tag`.
///
/// The value is the big-endian interpretation of the four bytes, e.g.
/// `Tag::new(b"smcp") == 0x736D6370`.
struct Tag {
    uint32_t value = 0;

    constexpr Tag() = default;
    explicit constexpr Tag(uint32_t v) : value(v) {}

    /// Port of `Tag::new`: `u32::from_be_bytes(*bytes)`.
    static constexpr Tag from_bytes(const char (&bytes)[5]) {
        return Tag((uint32_t(uint8_t(bytes[0])) << 24) | (uint32_t(uint8_t(bytes[1])) << 16) |
                   (uint32_t(uint8_t(bytes[2])) << 8) | uint32_t(uint8_t(bytes[3])));
    }

    /// Port of `Tag::from_be_bytes`.
    static constexpr Tag from_be_bytes(const char (&bytes)[5]) { return from_bytes(bytes); }

    /// Port of `Tag::to_be_bytes`.
    constexpr std::array<char, 5> to_be_bytes() const {
        return {char(value >> 24), char(value >> 16), char(value >> 8), char(value), '\0'};
    }

    /// Port of `Tag::to_bytes`-style use: the four raw characters.
    std::string to_string() const {
        std::string out(4, '\0');
        out[0] = char(value >> 24);
        out[1] = char(value >> 16);
        out[2] = char(value >> 8);
        out[3] = char(value);
        return out;
    }

    constexpr bool is_null() const { return value == 0; }
    constexpr bool operator==(const Tag&) const = default;
    constexpr auto operator<=>(const Tag&) const = default;
};

/// Port of `Tag::new` as a free helper for `constexpr` constants.
constexpr Tag tag_from_bytes(char a, char b, char c, char d) {
    return Tag((uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) |
               (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d)));
}

/// Port of `tag.rs TagExt::from_bytes` used with string literals.
constexpr Tag tag_from_bytes(const char (&bytes)[5]) { return Tag::from_bytes(bytes); }

/// Port of `TagExt::from_bytes_lossy`: pad with spaces to four bytes.
inline Tag tag_from_bytes_lossy(std::string_view bytes) {
    char array[4] = {' ', ' ', ' ', ' '};
    for (size_t i = 0; i < bytes.size() && i < 4; ++i) array[i] = bytes[i];
    return Tag((uint32_t(uint8_t(array[0])) << 24) | (uint32_t(uint8_t(array[1])) << 16) |
               (uint32_t(uint8_t(array[2])) << 8) | uint32_t(uint8_t(array[3])));
}

/// Port of `TagExt::to_uppercase`.
[[nodiscard]] Tag to_uppercase(Tag tag);

/// Port of `new_tag_from_script`: the script's modern four-letter tag, where it
/// has one.
[[nodiscard]] std::optional<Tag> new_tag_from_script(Script script);
/// Port of `old_tag_from_script`: the script's original four-letter tag.
[[nodiscard]] Tag old_tag_from_script(Script script);

/// Port of `Script::tags_for_language`.
///
/// `script_out` is the OpenType script tags to try, most preferred first;
/// `language_out` the language-system tags. Rust stores three of each inline,
/// which is the same bound the port keeps in the helper that fills them.
[[nodiscard]] std::pair<std::vector<Tag>, std::vector<Tag>> tags_for_language(
    std::optional<Script> script, const Language* language);

} // namespace harfrust
