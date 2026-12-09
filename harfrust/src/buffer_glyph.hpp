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
#include "scratch_flags.hpp"
#include "unicode/mod.hpp"

namespace harfrust {

/// Port of `Mask` where the shaper deals with glyph flags.
using GlyphMask = uint32_t;

/// Port of the `UnicodeProps` bit constants (the `bitflags` block in
/// `buffer.rs`). Named `unicode_props_bits` because the struct member is called
/// `unicode_props`.
namespace unicode_props_bits {
inline constexpr uint16_t GENERAL_CATEGORY = 0x001F;
inline constexpr uint16_t IGNORABLE = 0x0020;
inline constexpr uint16_t HIDDEN = 0x0040;
inline constexpr uint16_t CONTINUATION = 0x0080;
inline constexpr uint16_t CF_ZWJ = 0x0100;
inline constexpr uint16_t CF_ZWNJ = 0x0200;
inline constexpr uint16_t CF_VS = 0x0400;
inline constexpr uint16_t CF_AAT_DELETED = 0x0800;
} // namespace unicode_props_bits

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

    /// Port of `GlyphPosition::var`: a free word a pass can cache in. The
    /// Arabic stretch pass caches each tile's advance here between its measure
    /// and cut passes.
    uint32_t stretch_advance = 0;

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
    /// Port of `HANGUL_SHAPING_FEATURE_VAR`, an alias of
    /// `OT_SHAPER_VAR_U8_AUXILIARY_VAR` (u8, word 2, index 3). Holds which jamo
    /// class the glyph is, so `setup_masks` can pick `ljmo`/`vjmo`/`tjmo`.
    uint8_t hangul_shaping_feature = 0;
    /// Port of `INDIC_CATEGORY_VAR` (an alias of the shared auxiliary u8). The
    /// Indic shaper keeps the syllable category here; no run is both Indic and
    /// Arabic, so upstream they share the byte.
    uint8_t indic_category = 0;
    /// Port of `INDIC_POSITION_VAR` (the category byte's high nibble and a
    /// second byte in Rust's packing; a named field here).
    uint8_t indic_position = 0;
    /// Port of `ARABIC_SHAPING_ACTION_VAR`, the *same* alias: upstream the
    /// Arabic and Hangul shapers share one byte because no run is both. The
    /// port keeps two names for the same storage requirement and documents it,
    /// so a reader cannot mistake them for independent fields.
    uint8_t arabic_shaping_action = 0;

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
    /// Port of the `hangul_shaping_feature` accessor pair.
    [[nodiscard]] uint8_t get_hangul_shaping_feature() const { return hangul_shaping_feature; }
    void set_hangul_shaping_feature(uint8_t v) { hangul_shaping_feature = v; }
    /// Port of the `arabic_shaping_action` accessor pair.
    [[nodiscard]] uint8_t get_arabic_shaping_action() const { return arabic_shaping_action; }
    void set_arabic_shaping_action(uint8_t v) { arabic_shaping_action = v; }
    /// Port of the `indic_category` accessor pair.
    [[nodiscard]] uint8_t get_indic_category() const { return indic_category; }
    void set_indic_category(uint8_t v) { indic_category = v; }
    /// Port of the `indic_position` accessor pair.
    [[nodiscard]] uint8_t get_indic_position() const { return indic_position; }
    void set_indic_position(uint8_t v) { indic_position = v; }

    /// Port of `KHMER_CATEGORY_VAR` (an alias of the shared category u8).
    /// Khmer, Myanmar and USE each alias the same byte upstream, so the port
    /// gives each its own accessor over the same field name they use.
    [[nodiscard]] uint8_t get_khmer_category() const { return indic_category; }
    void set_khmer_category(uint8_t v) { indic_category = v; }
    /// Port of `MYANMAR_CATEGORY_VAR`.
    [[nodiscard]] uint8_t get_myanmar_category() const { return indic_category; }
    void set_myanmar_category(uint8_t v) { indic_category = v; }
    /// Port of `USE_CATEGORY_VAR`.
    [[nodiscard]] uint8_t get_use_category() const { return indic_category; }
    void set_use_category(uint8_t v) { indic_category = v; }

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

    // ---- Unicode props (port of `impl GlyphInfo` in ot/layout.rs) --------
    // Rust puts these in `ot/layout.rs`; C++ cannot add members to a struct
    // from another header, so they live beside the fields they read. The file
    // that mirrors them upstream is noted on each group.

    /// Port of `set_general_category`: replaces the low five bits, keeping the
    /// rest of the low byte.
    void set_general_category(unicode::GeneralCategory gen_cat) {
        const uint16_t n = uint16_t(gen_cat.value) |
                           (unicode_props & uint16_t(0xFF & ~unicode_props_bits::GENERAL_CATEGORY));
        unicode_props = n;
    }
    /// Port of `general_category`.
    [[nodiscard]] unicode::GeneralCategory general_category() const {
        return unicode::GeneralCategory{
            uint8_t(unicode_props & unicode_props_bits::GENERAL_CATEGORY)};
    }
    /// Port of `is_unicode_mark`.
    [[nodiscard]] bool is_unicode_mark() const { return general_category().is_mark(); }
    /// Port of `init_unicode_props`: fills `unicode_props` from the codepoint,
    /// raising the scratch flags this shape depends on.
    ///
    /// Rust takes `&mut ScratchFlags`; the port takes `uint32_t&` so the caller's
    /// `Buffer::scratch_flags` field can be passed directly.
    void init_unicode_props(uint32_t& scratch_flags) {
        const uint32_t u = glyph_id;

        // The ASCII fast path: the category is known without a table lookup.
        uint16_t props;
        if (u < 128) {
            props = uint16_t(unicode::GeneralCategory::ASCII[u].value);
        } else {
            const unicode::GeneralCategory gc = unicode::char_ext::general_category(u);
            props = uint16_t(gc.value);
            if (unicode::char_ext::is_default_ignorable(u)) {
                props |= unicode_props_bits::IGNORABLE;
                scratch_flags |= scratch_flags::HAS_DEFAULT_IGNORABLES;

                switch (u) {
                    case 0x200C: props |= unicode_props_bits::CF_ZWNJ; break;
                    case 0x200D: props |= unicode_props_bits::CF_ZWJ; break;

                    // Mongolian free variation selectors are hidden like
                    // default-ignorables but must stay non-ignorable while
                    // shaping, so they need their own bit.
                    case 0x180B:
                    case 0x180C:
                    case 0x180D:
                    case 0x180F:
                        props |= unicode_props_bits::HIDDEN;
                        break;

                    // Tag characters need the same treatment.
                    default:
                        if (u >= 0xE0020 && u <= 0xE007F) {
                            props |= unicode_props_bits::HIDDEN;
                        } else if (u == 0x034F) {
                            // CGJ must not be skipped during GSUB either.
                            props |= unicode_props_bits::HIDDEN;
                            scratch_flags |= scratch_flags::HAS_CGJ;
                        }
                        break;
                }
            }

            if (gc.is_mark()) {
                scratch_flags |= scratch_flags::HAS_CONTINUATIONS;
                props |= unicode_props_bits::CONTINUATION;
                props |= uint16_t(unicode::char_ext::modified_combining_class(u)) << 8;
            }
        }

        set_unicode_props(props);
    }
    /// Port of `set_modified_combining_class`.
    void set_modified_combining_class(uint8_t modified_class) {
        if (!is_unicode_mark()) return;
        unicode_props = uint16_t((uint16_t(modified_class) << 8) | (unicode_props & 0xFF));
    }
    /// Port of `modified_combining_class`.
    [[nodiscard]] uint8_t modified_combining_class() const {
        return is_unicode_mark() ? uint8_t(unicode_props >> 8) : 0;
    }
    /// Port of `is_unicode_space`.
    [[nodiscard]] bool is_unicode_space() const {
        return general_category() == unicode::GeneralCategory::SPACE_SEPARATOR;
    }
    /// Port of `set_unicode_space_fallback_type`.
    void set_unicode_space_fallback_type(uint8_t s) {
        if (!is_unicode_space()) return;
        unicode_props = uint16_t((uint16_t(s) << 8) | (unicode_props & 0xFF));
    }
    /// Port of `unicode_space_fallback_type`.
    [[nodiscard]] uint8_t unicode_space_fallback_type() const {
        return is_unicode_space() ? uint8_t(unicode_props >> 8) : 0;
    }
    /// Port of `is_variation_selector`.
    [[nodiscard]] bool is_variation_selector() const {
        const bool a = general_category() == unicode::GeneralCategory::FORMAT;
        const bool b = (unicode_props & unicode_props_bits::CF_VS) != 0;
        return a && b;
    }
    /// Port of `is_default_ignorable`.
    [[nodiscard]] bool is_default_ignorable() const {
        const bool n = (unicode_props & unicode_props_bits::IGNORABLE) != 0;
        return n && !substituted();
    }
    /// Port of `_set_default_ignorable`.
    void set_default_ignorable() { unicode_props |= unicode_props_bits::IGNORABLE; }
    /// Port of `clear_default_ignorable`.
    void clear_default_ignorable() {
        unicode_props &= uint16_t(~unicode_props_bits::IGNORABLE);
    }
    /// Port of `is_hidden`.
    [[nodiscard]] bool is_hidden() const {
        return (unicode_props & unicode_props_bits::HIDDEN) != 0;
    }
    /// Port of `unhide`: clears the hidden bit (the CGJ path uses it).
    void unhide() { unicode_props &= uint16_t(~unicode_props_bits::HIDDEN); }
    /// Port of `set_variation_selector`.
    void set_variation_selector(bool customize) {
        if (customize) {
            set_general_category(unicode::GeneralCategory::FORMAT);
            unicode_props |= unicode_props_bits::CF_VS;
        } else {
            // Reset to the original condition.
            set_general_category(unicode::GeneralCategory::NON_SPACING_MARK);
        }
    }
    /// Port of `is_continuation`.
    [[nodiscard]] bool is_continuation() const {
        return (unicode_props & unicode_props_bits::CONTINUATION) != 0;
    }
    /// Port of `set_continuation`.
    void set_continuation() { unicode_props |= unicode_props_bits::CONTINUATION; }
    /// Port of `clear_continuation`.
    void clear_continuation() { unicode_props &= uint16_t(~unicode_props_bits::CONTINUATION); }
    /// Port of `is_unicode_format`.
    [[nodiscard]] bool is_unicode_format() const {
        return general_category() == unicode::GeneralCategory::FORMAT;
    }
    /// Port of `is_zwnj`.
    [[nodiscard]] bool is_zwnj() const {
        return is_unicode_format() && (unicode_props & unicode_props_bits::CF_ZWNJ) != 0;
    }
    /// Port of `is_zwj`.
    [[nodiscard]] bool is_zwj() const {
        return is_unicode_format() && (unicode_props & unicode_props_bits::CF_ZWJ) != 0;
    }

    // ---- glyph props (port of `impl GlyphInfo` in ot/layout.rs) ----------

    /// Port of `IS_LIG_BASE`: bit 4 of `lig_props` marks a ligature glyph.
    static constexpr uint8_t IS_LIG_BASE = 0x10;

    /// Port of `set_lig_props_for_ligature`.
    void set_lig_props_for_ligature(uint8_t lig_id, uint8_t lig_num_comps) {
        lig_props = uint8_t((lig_id << 5) | IS_LIG_BASE | (lig_num_comps & 0x0F));
    }
    /// Port of `set_lig_props_for_mark`.
    void set_lig_props_for_mark(uint8_t lig_id, uint8_t lig_comp) {
        lig_props = uint8_t((lig_id << 5) | (lig_comp & 0x0F));
    }
    /// Port of `set_lig_props_for_component`.
    void set_lig_props_for_component(uint8_t comp) { set_lig_props_for_mark(0, comp); }
    /// Port of `lig_id`.
    [[nodiscard]] uint8_t lig_id() const { return uint8_t(lig_props >> 5); }
    /// Port of `ligated_internal`.
    [[nodiscard]] bool ligated_internal() const { return (lig_props & IS_LIG_BASE) != 0; }
    /// Port of `lig_comp`.
    [[nodiscard]] uint8_t lig_comp() const {
        return ligated_internal() ? 0 : uint8_t(lig_props & 0x0F);
    }
    /// Port of `lig_num_comps`.
    [[nodiscard]] uint8_t lig_num_comps() const {
        if ((glyph_props & glyph_props::LIGATURE) != 0 && ligated_internal()) {
            return uint8_t(lig_props & 0x0F);
        }
        return 1;
    }
    /// Port of `lig_num_comps_in_ligation`.
    [[nodiscard]] uint8_t lig_num_comps_in_ligation() const {
        if (multiplied() && lig_comp() != 0) return 0;
        return lig_num_comps();
    }
    /// Port of `is_base_glyph`.
    [[nodiscard]] bool is_base_glyph() const {
        return (glyph_props & glyph_props::BASE_GLYPH) != 0;
    }
    /// Port of `is_ligature`.
    [[nodiscard]] bool is_ligature() const {
        return (glyph_props & glyph_props::LIGATURE) != 0;
    }
    /// Port of `is_mark`.
    [[nodiscard]] bool is_mark() const {
        return (glyph_props & glyph_props::MARK) != 0;
    }
    /// Port of `substituted`.
    [[nodiscard]] bool substituted() const {
        return (glyph_props & glyph_props::SUBSTITUTED) != 0;
    }
    /// Port of `AAT_DELETED`: a flag glyph flags word marking a removed glyph.
    [[nodiscard]] bool aat_deleted() const { return (glyph_props & 0x0800) != 0; }
    void set_aat_deleted() { glyph_props |= 0x0800; }

    /// Port of `clear_substituted`.
    void clear_substituted() {
        glyph_props &= uint16_t(~uint16_t(glyph_props::SUBSTITUTED));
    }
    /// Port of `ligated`.
    [[nodiscard]] bool ligated() const {
        return (glyph_props & glyph_props::LIGATED) != 0;
    }
    /// Port of `multiplied`.
    [[nodiscard]] bool multiplied() const {
        return (glyph_props & glyph_props::MULTIPLIED) != 0;
    }
    /// Port of `ligated_and_didnt_multiply`.
    [[nodiscard]] bool ligated_and_didnt_multiply() const {
        return ligated() && !multiplied();
    }
    /// Port of `clear_ligated_and_multiplied`.
    void clear_ligated_and_multiplied() {
        glyph_props &= uint16_t(~(glyph_props::LIGATED | glyph_props::MULTIPLIED));
    }
};

// `GlyphFlags` and `GlyphInfo` are declared above; the Unicode bit constants
// they use come from `unicode_props` in this header's namespace.


} // namespace harfrust
