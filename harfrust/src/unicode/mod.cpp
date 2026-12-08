// Port of harfrust-0.16.1/src/unicode/mod.rs (the non-table half).
//
// Canonical composition and decomposition, the modified combining-class table
// and the code point predicates. The packtab property tables live in
// `ucd_table.hpp`; their lookups are transcribed there, and this file builds
// the algorithmic pieces on top of them.

#include "unicode/mod.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace harfrust {
namespace unicode {

namespace {

// Port of `MODIFIED_COMBINING_CLASS`. Upstream writes it as a literal array of
// `u8`; every entry is a permutation of the class it replaces, so the numbers
// below are that same table with the constant names resolved.
constexpr uint8_t MODIFIED_COMBINING_CLASS[256] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x16, 0x0F, 0x10, 0x11, 0x17, 0x12,
    0x13, 0x14, 0x15, 0x0E, 0x18, 0x0C, 0x19, 0x0D,
    0x0A, 0x0B, 0x1A, 0x1C, 0x1D, 0x1E, 0x1F, 0x20,
    0x21, 0x1B, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
    0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
    0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
    0x50, 0x51, 0x52, 0x53, 0x04, 0x55, 0x56, 0x57,
    0x58, 0x59, 0x5A, 0x05, 0x5C, 0x5D, 0x5E, 0x5F,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x03,
    0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77,
    0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F,
    0x80, 0x81, 0x84, 0x83, 0x83, 0x85, 0x86, 0x87,
    0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F,
    0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97,
    0x98, 0x99, 0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F,
    0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7,
    0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF,
    0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7,
    0xB8, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF,
    0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7,
    0xC8, 0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF,
    0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7,
    0xD8, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF,
    0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7,
    0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF,
    0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7,
    0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
};

// Hangul syllable arithmetic, port of the constants in `builtin`.
constexpr uint32_t S_BASE = 0xAC00;
constexpr uint32_t L_BASE = 0x1100;
constexpr uint32_t V_BASE = 0x1161;
constexpr uint32_t T_BASE = 0x11A7;
constexpr uint32_t L_COUNT = 19;
constexpr uint32_t V_COUNT = 21;
constexpr uint32_t T_COUNT = 28;
constexpr uint32_t N_COUNT = V_COUNT * T_COUNT;
constexpr uint32_t S_COUNT = L_COUNT * N_COUNT;

/// Port of `compose_hangul`.
std::optional<uint32_t> compose_hangul(uint32_t a, uint32_t b) {
    const uint32_t l = a;
    const uint32_t v = b;
    if (L_BASE <= l && l < (L_BASE + L_COUNT) && V_BASE <= v && v < (V_BASE + V_COUNT)) {
        return S_BASE + (l - L_BASE) * N_COUNT + (v - V_BASE) * T_COUNT;
    }
    if (S_BASE <= l && l <= (S_BASE + S_COUNT - T_COUNT) && T_BASE < v &&
        v < (T_BASE + T_COUNT) && (l - S_BASE) % T_COUNT == 0) {
        return l + (v - T_BASE);
    }
    return std::nullopt;
}

/// Port of `decompose_hangul`.
std::optional<std::pair<uint32_t, uint32_t>> decompose_hangul(uint32_t ab) {
    const uint32_t si = ab - S_BASE;  // `wrapping_sub`
    if (si >= S_COUNT) return std::nullopt;
    if (si % T_COUNT != 0) {
        // LV,T
        return std::pair{S_BASE + (si / T_COUNT) * T_COUNT, T_BASE + (si % T_COUNT)};
    }
    // L,V
    return std::pair{L_BASE + (si / N_COUNT), V_BASE + (si % N_COUNT) / T_COUNT};
}

} // namespace

std::optional<uint32_t> compose(uint32_t a, uint32_t b) {
    // Hangul is handled algorithmically.
    if (auto ab = compose_hangul(a, b)) return ab;

    uint32_t u;
    if ((a & 0xFFFFF800) == 0x0000 && (b & 0xFFFFFF80) == 0x0300) {
        // If "a" is small enough and "b" is in the U+0300 range, the
        // composition data is encoded in a 32-bit array sorted by the "a,b"
        // pair.
        const uint32_t k = encode3_11_7_14(a, b, 0);
        constexpr uint32_t mask = 0x001FFFFF;
        const uint32_t key_mask = encode3_11_7_14(mask, mask, 0);
        const auto* begin = std::begin(ucd_dm2_u32_map);
        const auto* end = std::end(ucd_dm2_u32_map);
        // `binary_search_by` on the masked key, as upstream does.
        const auto* it = std::lower_bound(begin, end, k,
                                          [key_mask](uint32_t probe, uint32_t key) {
                                              return (probe & key_mask) < key;
                                          });
        if (it == end || (*it & key_mask) != k) return std::nullopt;
        u = decode3_11_7_14_3(*it);
    } else {
        // Otherwise it is stored in a 64-bit array sorted by the "a,b" pair.
        const uint64_t k = encode3(a, b, 0);
        constexpr uint32_t mask = 0x001FFFFF;
        const uint64_t key_mask = encode3(mask, mask, 0);
        const auto* begin = std::begin(ucd_dm2_u64_map);
        const auto* end = std::end(ucd_dm2_u64_map);
        const auto* it = std::lower_bound(begin, end, k,
                                          [key_mask](uint64_t probe, uint64_t key) {
                                              return (probe & key_mask) < key;
                                          });
        if (it == end || (*it & key_mask) != k) return std::nullopt;
        u = decode3_3(*it);
    }

    if (u == 0) return std::nullopt;
    return u;
}

namespace {

/// Port of `decompose_impl`: one step of canonical decomposition.
std::optional<std::pair<uint32_t, uint32_t>> decompose_impl(uint32_t ab) {
    if (auto hb = decompose_hangul(ab)) return hb;

    uint32_t i = ucd_dm(ab);
    // If no data, there's no decomposition.
    if (i == 0) return std::nullopt;
    i -= 1;

    constexpr size_t p0_len = std::size(ucd_dm1_p0_map);
    constexpr size_t p2_len = std::size(ucd_dm1_p2_map);

    if (i < p0_len + p2_len) {
        uint32_t a;
        if (i < p0_len) {
            a = ucd_dm1_p0_map[i];
        } else {
            const size_t j = i - p0_len;
            a = 0x20000 | ucd_dm1_p2_map[j];
        }
        return std::pair{a, 0u};
    }

    i -= static_cast<uint32_t>(p0_len + p2_len);

    if (i < std::size(ucd_dm2_u32_map)) {
        const uint32_t v = ucd_dm2_u32_map[i];
        return std::pair{decode3_11_7_14_1(v), decode3_11_7_14_2(v)};
    }

    i -= static_cast<uint32_t>(std::size(ucd_dm2_u32_map));

    const uint64_t v = ucd_dm2_u64_map[i];
    return std::pair{decode3_1(v), decode3_2(v)};
}

} // namespace

std::optional<Decomposed> decompose(uint32_t codepoint) {
    const auto impl = decompose_impl(codepoint);
    if (!impl) return std::nullopt;
    if (impl->second == 0) return Decomposed::singleton(impl->first);
    return Decomposed::pair(impl->first, impl->second);
}

namespace char_ext {

uint8_t modified_combining_class(uint32_t c) {
    // Reorder SAKOT to ensure it comes after any tone marks.
    if (c == 0x1A60) return 254;
    // Reorder PADMA to ensure it comes after any vowel marks.
    if (c == 0x0FC6) return 254;
    // Reorder TSA -PHRU to reorder before U+0F74
    if (c == 0x0F39) return 127;

    return MODIFIED_COMBINING_CLASS[combining_class(c)];
}

bool is_default_ignorable(uint32_t ch) {
    const uint32_t plane = ch >> 16;
    if (plane == 0) {
        // BMP
        const uint32_t page = ch >> 8;
        switch (page) {
            case 0x00: return ch == 0x00AD;
            case 0x03: return ch == 0x034F;
            case 0x06: return ch == 0x061C;
            case 0x17: return ch >= 0x17B4 && ch <= 0x17B5;
            case 0x18: return ch >= 0x180B && ch <= 0x180F;
            case 0x20:
                return (ch >= 0x200B && ch <= 0x200F) || (ch >= 0x202A && ch <= 0x202E) ||
                       (ch >= 0x2060 && ch <= 0x206F);
            case 0xFE: return (ch >= 0xFE00 && ch <= 0xFE0F) || ch == 0xFEFF;
            case 0xFF: return ch >= 0xFFF0 && ch <= 0xFFF8;
            default: return false;
        }
    }
    // Other planes
    switch (plane) {
        case 0x01: return ch >= 0x1D173 && ch <= 0x1D17A;
        case 0x0E: return ch >= 0xE0000 && ch <= 0xE0FFF;
        default: return false;
    }
}

std::optional<Codepoint> vertical(uint32_t c) {
    // Port of `CharExt::vertical`. The crate hard-codes the table rather than
    // reading `VerticalOrientation.txt`; this is that list.
    switch (c >> 8) {
        case 0x20:
            switch (c) {
                case 0x2013: return 0xfe32;  // EN DASH
                case 0x2014: return 0xfe31;  // EM DASH
                case 0x2025: return 0xfe30;  // TWO DOT LEADER
                case 0x2026: return 0xfe19;  // HORIZONTAL ELLIPSIS
                default: return std::nullopt;
            }
        case 0x30:
            switch (c) {
                case 0x3001: return 0xfe11;  // IDEOGRAPHIC COMMA
                case 0x3002: return 0xfe12;  // IDEOGRAPHIC FULL STOP
                case 0x3008: return 0xfe3f;  // LEFT ANGLE BRACKET
                case 0x3009: return 0xfe40;  // RIGHT ANGLE BRACKET
                case 0x300a: return 0xfe3d;  // LEFT DOUBLE ANGLE BRACKET
                case 0x300b: return 0xfe3e;  // RIGHT DOUBLE ANGLE BRACKET
                case 0x300c: return 0xfe41;  // LEFT CORNER BRACKET
                case 0x300d: return 0xfe42;  // RIGHT CORNER BRACKET
                case 0x300e: return 0xfe43;  // LEFT WHITE CORNER BRACKET
                case 0x300f: return 0xfe44;  // RIGHT WHITE CORNER BRACKET
                case 0x3010: return 0xfe3b;  // LEFT BLACK LENTICULAR BRACKET
                case 0x3011: return 0xfe3c;  // RIGHT BLACK LENTICULAR BRACKET
                case 0x3014: return 0xfe39;  // LEFT TORTOISE SHELL BRACKET
                case 0x3015: return 0xfe3a;  // RIGHT TORTOISE SHELL BRACKET
                case 0x3016: return 0xfe17;  // LEFT WHITE LENTICULAR BRACKET
                case 0x3017: return 0xfe18;  // RIGHT WHITE LENTICULAR BRACKET
                default: return std::nullopt;
            }
        case 0xfe:
            return c == 0xfe4f ? std::optional<Codepoint>(0xfe34) : std::nullopt;  // WAVY LOW LINE
        case 0xff:
            switch (c) {
                case 0xff01: return 0xfe15;  // FULLWIDTH EXCLAMATION MARK
                case 0xff08: return 0xfe35;  // FULLWIDTH LEFT PARENTHESIS
                case 0xff09: return 0xfe36;  // FULLWIDTH RIGHT PARENTHESIS
                case 0xff0c: return 0xfe10;  // FULLWIDTH COMMA
                case 0xff1a: return 0xfe13;  // FULLWIDTH COLON
                case 0xff1b: return 0xfe14;  // FULLWIDTH SEMICOLON
                case 0xff1f: return 0xfe16;  // FULLWIDTH QUESTION MARK
                case 0xff3b: return 0xfe47;  // FULLWIDTH LEFT SQUARE BRACKET
                case 0xff3d: return 0xfe48;  // FULLWIDTH RIGHT SQUARE BRACKET
                case 0xff3f: return 0xfe33;  // FULLWIDTH LOW LINE
                case 0xff5b: return 0xfe37;  // FULLWIDTH LEFT CURLY BRACKET
                case 0xff5d: return 0xfe38;  // FULLWIDTH RIGHT CURLY BRACKET
                default: return std::nullopt;
            }
        default: return std::nullopt;
    }
}

} // namespace char_ext

} // namespace unicode
} // namespace harfrust

