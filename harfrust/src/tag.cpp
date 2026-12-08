// Port of harfrust-0.16.1/src/tag.rs, the language/script tag resolution.
//
// Two questions live here. `tags_for_language` turns a script and a BCP 47
// language into the OpenType script and language-system tags to try, in
// preference order — including HarfBuzz's `-hbsc`/`-hbot` private-use escape
// hatches, which let a caller name a tag directly. `tags_from_language` maps a
// BCP 47 prefix onto OpenType language-system tags through the generated
// table.

#include "tag.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "language.hpp"
#include "script.hpp"
#include "tag_table.hpp"

namespace harfrust {

namespace {

using tag_table::ThreeTags;

/// Port of `all_tags_from_script`: the OpenType script tags for a script, most
/// preferred first.
void all_tags_from_script(std::optional<Script> script, ThreeTags& tags) {
    if (!script.has_value()) return;

    if (const auto tag = new_tag_from_script(*script); tag.has_value()) {
        // `Script::MYANMAR` maps to `mym2`, but there is no `mym3`.
        if (!(*tag == Tag::from_bytes("mym2"))) {
            Tag tag3 = *tag;
            // `tag3[3] = b'3'`: the low byte of the big-endian value.
            tag3 = Tag((tag3.value & 0xFFFFFF00u) | uint32_t(uint8_t('3')));
            tags.push(tag3);
        }
        if (!tags.is_full()) tags.push(*tag);
    }

    if (!tags.is_full()) tags.push(old_tag_from_script(*script));
}

/// Port of `tags_from_language`: the OpenType language-system tags for a BCP 47
/// language prefix.
void tags_from_language(std::string_view language, ThreeTags& tags) {
    // A match on several subtags wins.
    {
        tag_table::ThreeTags complex_tags{};
        if (tag_table::tags_from_complex_language(language, complex_tags)) {
            for (size_t i = 0; i < complex_tags.size(); ++i) tags.push(complex_tags[i]);
            return;
        }
    }

    std::string_view sublang = language;

    // Find a language in the first component; an extended language subtag wins
    // when there is one.
    if (const size_t i = language.find('-'); i != std::string_view::npos) {
        if (language.size() >= 6) {
            const std::string_view rest = language.substr(i + 1);
            const size_t j = rest.find('-');
            const bool extlang = j != std::string_view::npos ? j == 3 : rest.size() == 3;
            if (extlang && ((language[i + 1] >= 'a' && language[i + 1] <= 'z') ||
                            (language[i + 1] >= 'A' && language[i + 1] <= 'Z'))) {
                sublang = rest;
            }
        }
    }

    const auto& languages = tag_table::OPEN_TYPE_LANGUAGES;

    // `LANGUAGES.binary_search_by(|v| lang_cmp(&v.language, sublang))`: the
    // comparator is not an ordering on the search key, so the port walks the
    // table exactly as Rust's binary search does rather than substituting
    // `lower_bound`.
    auto language_bytes_of = [](const tag_table::LangTag& entry) {
        size_t n = 0;
        while (n < 4 && entry.language[n] != 0) ++n;
        return std::string_view(reinterpret_cast<const char*>(entry.language.data()), n);
    };

    // Port of `lang_cmp`.
    const auto lang_cmp = [](std::string_view s1, std::string_view s2) {
        const auto first_of = [](std::string_view s) {
            const size_t pos = s.find_first_of(std::string_view("-\0", 2));
            return pos == std::string_view::npos ? s.size() : pos;
        };
        const size_t da = first_of(s1);
        const size_t db = first_of(s2);
        const size_t n = std::max(da, db);
        return s1.substr(0, std::min(n, s1.size()))
            .compare(s2.substr(0, std::min(n, s2.size())));
    };

    size_t lo = 0;
    size_t hi = languages.size();
    size_t found = SIZE_MAX;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int cmp = lang_cmp(language_bytes_of(languages[mid]), sublang);
        if (cmp == 0) {
            found = mid;
            break;
        }
        if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (found != SIZE_MAX) {
        // Step back to the first entry with the same language.
        size_t idx = found;
        while (idx != 0 && language_bytes_of(languages[idx]) ==
                               language_bytes_of(languages[idx - 1])) {
            --idx;
        }

        const size_t len = std::min(tags.left(), languages.size() - idx - 1);
        for (size_t i = 0; i < len; ++i) {
            if (language_bytes_of(languages[idx + i]) != language_bytes_of(languages[idx])) {
                break;
            }
            if (languages[idx + i].tag.is_null()) break;
            if (tags.is_full()) break;
            tags.push(languages[idx + i].tag);
        }
        return;
    }

    if (language.size() == 3) {
        tags.push(to_uppercase(tag_from_bytes_lossy(language)));
    }
}

/// Port of `parse_private_use_subtag`: `-hbsc`/`-hbot` let a caller state an
/// OpenType tag directly.
bool parse_private_use_subtag(std::optional<std::string_view> private_use_subtag,
                              std::string_view prefix, bool lowercase, ThreeTags& tags) {
    if (!private_use_subtag.has_value()) return false;

    const size_t at = private_use_subtag->find(prefix);
    if (at == std::string_view::npos) return false;
    const std::string_view rest = private_use_subtag->substr(at + prefix.size());

    Tag tag_value{};
    if (!rest.empty() && rest[0] == '-') {
        // Hexadecimal tags encode four bytes without case normalization.
        const std::string_view hex = rest.substr(1);
        if (hex.size() < 8) return false;
        uint32_t value = 0;
        for (size_t i = 0; i < 8; ++i) {
            const char c = hex[i];
            int digit;
            if (c >= '0' && c <= '9') {
                digit = c - '0';
            } else if (c >= 'a' && c <= 'f') {
                digit = c - 'a' + 10;
            } else if (c >= 'A' && c <= 'F') {
                digit = c - 'A' + 10;
            } else {
                return false;
            }
            value = (value << 4) | uint32_t(digit);
        }
        tag_value = Tag(value);
    } else {
        char collected[4] = {' ', ' ', ' ', ' '};
        size_t n = 0;
        for (size_t i = 0; i < rest.size() && n < 4; ++i) {
            const char c = rest[i];
            const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                               (c >= '0' && c <= '9');
            if (!alnum) break;
            collected[n++] = lowercase ? ((c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c)
                                       : ((c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c);
        }
        if (n == 0) return false;
        tag_value = Tag((uint32_t(uint8_t(collected[0])) << 24) |
                        (uint32_t(uint8_t(collected[1])) << 16) |
                        (uint32_t(uint8_t(collected[2])) << 8) | uint32_t(uint8_t(collected[3])));
    }

    // Some bits magic from HarfBuzz: a tag that only differs from `DFLT` in
    // case is turned back into `DFLT`.
    if ((tag_value.value & 0xDFDFDFDFu) == Tag::from_bytes("DFLT").value) {
        tag_value = Tag(tag_value.value ^ ~0xDFDFDFDFu);
    }

    tags.push(tag_value);
    return true;
}

} // namespace

/// Port of `new_tag_from_script`.
std::optional<Tag> new_tag_from_script(Script script) {
    if (script == Script::BENGALI) return Tag::from_bytes("bng2");
    if (script == Script::DEVANAGARI) return Tag::from_bytes("dev2");
    if (script == Script::GUJARATI) return Tag::from_bytes("gjr2");
    if (script == Script::GURMUKHI) return Tag::from_bytes("gur2");
    if (script == Script::KANNADA) return Tag::from_bytes("knd2");
    if (script == Script::MALAYALAM) return Tag::from_bytes("mlm2");
    if (script == Script::ORIYA) return Tag::from_bytes("ory2");
    if (script == Script::TAMIL) return Tag::from_bytes("tml2");
    if (script == Script::TELUGU) return Tag::from_bytes("tel2");
    if (script == Script::MYANMAR) return Tag::from_bytes("mym2");
    return std::nullopt;
}

/// Port of `old_tag_from_script`.
Tag old_tag_from_script(Script script) {
    if (script == Script::MATH) return Tag::from_bytes("math");
    // Hiragana and Katakana both map to `kana`.
    if (script == Script::HIRAGANA) return Tag::from_bytes("kana");
    // Spaces at the end are preserved, unlike ISO 15924.
    if (script == Script::LAO) return Tag::from_bytes("lao ");
    if (script == Script::YI) return Tag::from_bytes("yi  ");
    if (script == Script::NKO) return Tag::from_bytes("nko ");
    if (script == Script::VAI) return Tag::from_bytes("vai ");

    // Otherwise, just change the first character to lowercase.
    return Tag(script.tag().value | 0x20000000u);
}

/// Port of `TagExt::to_uppercase`.
Tag to_uppercase(Tag tag) {
    return Tag((tag.value & 0xFF) | ((tag.value >> 8) & 0xFF) * 0x00000100u |
               ((tag.value >> 16) & 0xFF) * 0x00010000u |
               ((tag.value >> 24) & 0xFF) * 0x01000000u);
}

/// Port of `Script::tags_for_language`.
std::pair<std::vector<Tag>, std::vector<Tag>> tags_for_language(
    std::optional<Script> script, const Language* language) {
    bool needs_script = true;
    ThreeTags scripts{};

    // The two tag lists are small enough to build as vectors directly.
    std::vector<Tag> script_out;
    std::vector<Tag> language_out;

    // `ThreeTags` is fixed-size, so the language list is collected separately.
    ThreeTags languages{};

    std::optional<std::string_view> private_use_subtag;
    std::string_view prefix;

    if (language != nullptr) {
        const std::string_view lang = language->as_bytes();

        if (lang.size() >= 2 && lang[0] == 'x' && lang[1] == '-') {
            private_use_subtag = lang;
        } else {
            size_t i = 1;
            while (i < lang.size()) {
                if (i >= 1 && lang[i - 1] == '-' && i + 1 < lang.size() && lang[i + 1] == '-') {
                    if (lang[i] == 'x') {
                        private_use_subtag = lang.substr(i);
                        if (prefix.empty()) prefix = lang.substr(0, i - 1);
                        break;
                    }
                    prefix = lang.substr(0, i - 1);
                }
                ++i;
            }
            if (prefix.empty()) prefix = lang.substr(0, i);
        }

        needs_script = !parse_private_use_subtag(private_use_subtag, "-hbsc", true, scripts);

        const bool needs_language =
            !parse_private_use_subtag(private_use_subtag, "-hbot", false, languages);

        if (needs_language && !prefix.empty()) tags_from_language(prefix, languages);
    }

    if (needs_script) all_tags_from_script(script, scripts);

    for (size_t i = 0; i < scripts.size(); ++i) script_out.push_back(scripts[i]);
    for (size_t i = 0; i < languages.size(); ++i) language_out.push_back(languages[i]);
    return {script_out, language_out};
}

} // namespace harfrust
