// Port of harfrust-0.16.1/src/script.rs (the non-constant part).

#include "script.hpp"

namespace harfrust {

namespace {

constexpr uint32_t tag_value(Script s) { return s.value.value; }

} // namespace

std::optional<Script> Script::from_iso15924_tag(Tag tag) {
    if (tag.value == 0) return std::nullopt;

    // Be lenient, adjust case (one capital letter followed by three small).
    const uint32_t adjusted = (tag.value & 0xDFDFDFDFu) | 0x00202020u;

    if ((adjusted & 0xE0E0E0E0u) != 0x40606060u) {
        return Script{Script::UNKNOWN.value};
    }

    // Script variants from https://unicode.org/iso15924/
    //
    // The arms compare against the *literal* variant tags (b"Aran" etc.) and
    // return the canonical constant, so `Hans`/`Hant` come back as `Hani` (the
    // tag of `Script::HAN`). Comparing against the constants instead would be
    // wrong: `Script::HAN` is `Hani`, which would never match `Hans`.
    constexpr uint32_t kAran = 0x4172616E; // Aran
    constexpr uint32_t kCyrs = 0x43797273; // Cyrs
    constexpr uint32_t kGeok = 0x47656F6B; // Geok
    constexpr uint32_t kHans = 0x48616E73; // Hans
    constexpr uint32_t kHant = 0x48616E74; // Hant
    constexpr uint32_t kJamo = 0x4A616D6F; // Jamo
    constexpr uint32_t kLatf = 0x4C617466; // Latf
    constexpr uint32_t kLatg = 0x4C617467; // Latg
    constexpr uint32_t kSyre = 0x53797265; // Syre
    constexpr uint32_t kSyrj = 0x5379726A; // Syrj
    constexpr uint32_t kSyrn = 0x5379726E; // Syrn

    switch (adjusted) {
        case kAran: return Script{Script::ARABIC.value};
        case kCyrs: return Script{Script::CYRILLIC.value};
        case kGeok: return Script{Script::GEORGIAN.value};
        case kHans:
        case kHant: return Script{Script::HAN.value};
        case kJamo: return Script{Script::HANGUL.value};
        case kLatf:
        case kLatg: return Script{Script::LATIN.value};
        case kSyre:
        case kSyrj:
        case kSyrn: return Script{Script::SYRIAC.value};
        default: return Script{Tag(adjusted)};
    }
}

} // namespace harfrust
