// Port of harfrust-0.16.1/src/language.rs
//
// Rust keeps the canonical bytes in a `SmallVec<[u8; 8]>`; the port uses a
// `std::string`, which is the same byte sequence and keeps `as_bytes`/`as_str`
// trivial.

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace harfrust {

/// A language tag used to select shaping rules.
class Language {
public:
    Language() = default;

    /// Port of `Language::new`: returns `nullopt` for empty input.
    static std::optional<Language> new_(std::string_view bytes) {
        if (bytes.empty()) return std::nullopt;
        return from_bytes(bytes);
    }

    /// Port of `Language::as_bytes`.
    const std::string& as_bytes() const { return bytes_; }
    /// Port of `Language::as_str`. The canonical form is ASCII, so this is the
    /// same string (Rust returns "" for invalid UTF-8, which cannot happen here).
    const std::string& as_str() const { return bytes_; }

    /// Port of `Language::matches_raw`.
    static bool matches_raw(std::string_view raw, const Language* specific) {
        if (raw.empty() || raw[0] == '\0') return specific == nullptr;

        if (specific == nullptr) return false;

        const std::string& spec = specific->as_bytes();
        size_t len = 0;
        for (char ch : raw.substr(0, std::min<size_t>(raw.size(), 63))) {
            const char byte = canonical_byte(static_cast<uint8_t>(ch));
            if (!is_ascii_alphanumeric(byte) && byte != '-') break;
            if (len >= spec.size() || spec[len] != byte) return false;
            ++len;
        }
        return spec.size() == len || (len < spec.size() && spec[len] == '-');
    }

    bool operator==(const Language&) const = default;

private:
    static Language from_bytes(std::string_view bytes) {
        Language lang;
        lang.bytes_.reserve(bytes.size());
        for (char ch : bytes) {
            lang.bytes_.push_back(canonical_byte(static_cast<uint8_t>(ch)));
        }
        return lang;
    }

    static char canonical_byte(uint8_t byte) {
        if (byte == '_') return '-';
        return static_cast<char>(byte >= 'A' && byte <= 'Z' ? byte - 'A' + 'a' : byte);
    }

    static bool is_ascii_alphanumeric(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }

    std::string bytes_;
};

/// Port of `FromStr for Language`.
inline std::optional<Language> language_from_str(std::string_view s) {
    return Language::new_(s);
}

} // namespace harfrust
