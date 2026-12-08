// Port of harfrust-0.16.1/src/buffer.rs, part 1: the glyph records and flags.
//
// Rust stores a few shaper-private values inside each `GlyphInfo` through the
// `declare_buffer_var!` macro, which packs typed fields into two `u32` words and
// type-puns them on access. The port spells those fields out as named members
// instead: same values, same widths, but readable in a debugger and impossible
// to alias by accident. The `Var` enum documents which Rust variable (and which
// word/index) each came from, so the mapping stays checkable against upstream.

#pragma once

#include <cstdint>
#include <vector>

#include "ot/map.hpp"

namespace harfrust {

/// Port of `Mask` where the shaper deals with glyph flags.
using GlyphMask = uint32_t;

/// Port of `GlyphFlags`: cluster properties reported after shaping.
///
/// The flags live in the low bits of a glyph's `mask`, exactly as upstream,
/// so `GlyphInfo::flags()` is just a reinterpretation.
struct GlyphFlags {
    uint32_t bits = 0;

    /// Breaking before this cluster may change shaping on either side.
    static constexpr uint32_t UNSAFE_TO_BREAK = 0x00000001;
    /// Changing text beside this cluster may affect shaping across the boundary.
    static constexpr uint32_t UNSAFE_TO_CONCAT = 0x00000002;
    /// A tatweel may be inserted at this position.
    static constexpr uint32_t SAFE_TO_INSERT_TATWEEL = 0x00000004;
    /// All currently defined flags.
    static constexpr uint32_t ALL = 0x00000007;
    /// The bits this port knows about; the rest are preserved but unused.
    static constexpr uint32_t DEFINED_BITS = ALL;

    /// Port of `from_bits_truncate`.
    [[nodiscard]] static constexpr GlyphFlags from_bits_truncate(uint32_t bits_) {
        return GlyphFlags{bits_ & DEFINED_BITS};
    }
    /// Port of `to_bits`.
    [[nodiscard]] constexpr uint32_t to_bits() const { return bits; }

    [[nodiscard]] constexpr bool is_unsafe_to_break() const {
        return intersects(UNSAFE_TO_BREAK);
    }
    [[nodiscard]] constexpr bool is_unsafe_to_concat() const {
        return intersects(UNSAFE_TO_CONCAT);
    }
    [[nodiscard]] constexpr bool is_safe_to_insert_tatweel() const {
        return intersects(SAFE_TO_INSERT_TATWEEL);
    }
    /// Port of `contains`: every bit of `other` is set in `self`.
    [[nodiscard]] constexpr bool contains(uint32_t other) const {
        return (bits & other) == other;
    }
    /// Port of `intersects`: any bit of `other` is set in `self`.
    [[nodiscard]] constexpr bool intersects(uint32_t other) const {
        return (bits & other) != 0;
    }

    // Operator overloads matching Rust's `BitOr`/`BitAnd`/`Not` impls.
    [[nodiscard]] constexpr GlyphFlags operator|(GlyphFlags rhs) const {
        return GlyphFlags{bits | rhs.bits};
    }
    constexpr GlyphFlags& operator|=(GlyphFlags rhs) {
        bits |= rhs.bits;
        return *this;
    }
    [[nodiscard]] constexpr GlyphFlags operator&(GlyphFlags rhs) const {
        return GlyphFlags{bits & rhs.bits};
    }
    constexpr GlyphFlags& operator&=(GlyphFlags rhs) {
        bits &= rhs.bits;
        return *this;
    }
    /// Port of `Not`: inverted but confined to `DEFINED_BITS`.
    [[nodiscard]] constexpr GlyphFlags operator~() const {
        return GlyphFlags{~bits & DEFINED_BITS};
    }

    constexpr bool operator==(const GlyphFlags&) const = default;
};

/// Port of `GlyphPropsFlags` (buffer.rs). The first three match the
/// `LookupFlags::Ignore*` numbers; the rest are internal.
namespace glyph_props {
inline constexpr uint16_t BASE_GLYPH = 0x02;
inline constexpr uint16_t LIGATURE = 0x04;
inline constexpr uint16_t MARK = 0x08;
inline constexpr uint16_t CLASS_MASK = BASE_GLYPH | LIGATURE | MARK;

inline constexpr uint16_t SUBSTITUTED = 0x10;
inline constexpr uint16_t LIGATED = 0x20;
inline constexpr uint16_t MULTIPLIED = 0x40;
inline constexpr uint16_t PRESERVE = SUBSTITUTED | LIGATED | MULTIPLIED;
} // namespace glyph_props

/// Port of `UnicodeProps`.
namespace unicode_props {
inline constexpr uint16_t GENERAL_CATEGORY = 0x001F;
inline constexpr uint16_t IGNORABLE = 0x0020;
inline constexpr uint16_t HIDDEN = 0x0040;
inline constexpr uint16_t CONTINUATION = 0x0080;
inline constexpr uint16_t CF_ZWJ = 0x0100;
inline constexpr uint16_t CF_ZWNJ = 0x0200;
inline constexpr uint16_t CF_VS = 0x0400;
inline constexpr uint16_t CF_AAT_DELETED = 0x0800;
} // namespace unicode_props

/// Port of `GlyphPosition`.
struct GlyphPosition {
    /// Horizontal advance after drawing this glyph.
    int32_t x_advance = 0;
    /// Vertical advance after drawing this glyph.
    int32_t y_advance = 0;
    /// Horizontal offset from the current point.
    int32_t x_offset = 0;
    /// Vertical offset from the current point.
    int32_t y_offset = 0;

    // Rust packs the attachment fields into a third `u32` through `var`; the
    // port keeps them as members. `attach_chain` is 0 for "no attachment".
    int16_t attach_chain = 0;
    uint8_t attach_type = 0;

    /// Port of `GlyphPosition::attach_chain` / `set_attach_chain`.
    [[nodiscard]] int16_t get_attach_chain() const { return attach_chain; }
    void set_attach_chain(int16_t n) { attach_chain = n; }
    /// Port of `attach_type` / `set_attach_type`; meaningless when the chain is 0.
    [[nodiscard]] uint8_t get_attach_type() const { return attach_type; }
    void set_attach_type(uint8_t n) { attach_type = n; }
};

/// Port of `GlyphInfo`.
///
/// Before shaping, `glyph_id` holds a Unicode codepoint; after shaping it holds
/// a glyph ID and `cluster` is the input index that produced it.
/// Port of `GlyphInfo`.
///
/// Before shaping, `glyph_id` holds a Unicode codepoint; after shaping it holds
/// a glyph ID and `cluster` is the input index that produced it.
struct GlyphInfo {
    /// Unicode codepoint before shaping; glyph ID after.
    ///
    /// Not confined to `u16`: glyphs set by the caller (invisible, not-found,
    /// variation-selector) can exceed the font's glyph count.
    uint32_t glyph_id = 0;
    /// The feature masks this glyph carries (`GlyphFlags` bits live here too).
    ot::Mask mask = 0;
    /// Index into the input text for this glyph's cluster.
    uint32_t cluster = 0;

    // The buffer variables, by their Rust names. See the file header for why
    // they are spelled out rather than packed into `vars[2]`.

    /// Port of `ot::layout::GlyphProps` (`GLYPH_PROPS_VAR`, u16, word 1 index 0).
    uint16_t glyph_props = 0;
    /// Port of `ot::layout::GlyphProps` ligature part (`LIG_PROPS_VAR`, u8,
    /// word 1 index 2).
    uint8_t lig_props = 0;
    /// Port of `ot::layout::GlyphProps` syllable (`SYLLABLE_VAR`, u8, word 1
    /// index 3).
    uint8_t syllable = 0;
    /// Port of `ot::layout::GlyphProps` Unicode properties (`UNICODE_PROPS_VAR`,
    /// u16, word 2 index 0).
    uint16_t unicode_props = 0;
    /// Port of `normalize.rs`'s normalizer glyph index
    /// (`NORMALIZER_GLYPH_INDEX_VAR`, u32, word 1).
    uint32_t normalizer_glyph_index = 0;

    // ---- accessors -------------------------------------------------------
    // Each pair is one `declare_buffer_var!` expansion upstream.

    [[nodiscard]] uint16_t get_glyph_props() const { return glyph_props; }
    void set_glyph_props(uint16_t v) { glyph_props = v; }
    [[nodiscard]] uint8_t get_lig_props() const { return lig_props; }
    void set_lig_props(uint8_t v) { lig_props = v; }
    [[nodiscard]] uint8_t get_syllable() const { return syllable; }
    void set_syllable(uint8_t v) { syllable = v; }
    [[nodiscard]] uint16_t get_unicode_props() const { return unicode_props; }
    void set_unicode_props(uint16_t v) { unicode_props = v; }
    [[nodiscard]] uint32_t get_normalizer_glyph_index() const {
        return normalizer_glyph_index;
    }
    void set_normalizer_glyph_index(uint32_t v) { normalizer_glyph_index = v; }

    // ---- glyph flags (port of `GlyphInfo::flags` and friends) ------------

    /// Port of `GlyphInfo::flags`: the low bits of `mask` are `GlyphFlags`.
    [[nodiscard]] constexpr GlyphFlags flags() const { return GlyphFlags{mask}; }
    /// Port of `unsafe_to_break`.
    [[nodiscard]] constexpr bool unsafe_to_break() const {
        return flags().is_unsafe_to_break();
    }
    /// Port of `unsafe_to_concat`.
    [[nodiscard]] constexpr bool unsafe_to_concat() const {
        return flags().is_unsafe_to_concat();
    }
    /// Port of `safe_to_insert_tatweel`.
    [[nodiscard]] constexpr bool safe_to_insert_tatweel() const {
        return flags().is_safe_to_insert_tatweel();
    }
};

// `GlyphFlags` is declared above `GlyphInfo`, so these can use it directly.


} // namespace harfrust
