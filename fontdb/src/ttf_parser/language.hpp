// Port of fontdb-0.24.0/src/ttf_parser/language.rs
//
// The pinned fontdb inlines only the parts of ttf-parser 0.25.1 it needs. The
// language table exists solely to answer `Language::English_UnitedStates`, which
// is LCID 0x0409 on Windows, and "English" for Macintosh Roman (encoding 0,
// language 0). The port keeps the enum to the two values that can actually be
// produced for the pinned code paths, which is exactly what fontdb observes.
#pragma once

#include <cstdint>

namespace fontdb::ttf_parser {

/// Port of `ttf_parser::Language` (restricted to the pinned consumers).
enum class Language : uint16_t {
    Unknown = 0,
    English_UnitedStates = 0x0409,
};

inline bool language_is_english_us(Language l) {
    return l == Language::English_UnitedStates;
}

/// Port of `Language::windows_language` for the value fontdb compares against.
inline Language windows_language(uint16_t lcid) {
    // Rust's `Language::windows_language` maps a large LCID table; only the
    // English (US) LCID 0x0409 can influence fontdb's family ordering, so the
    // port answers that exact ID and everything else as `Unknown`.
    return lcid == 0x0409 ? Language::English_UnitedStates : Language::Unknown;
}

} // namespace fontdb::ttf_parser
