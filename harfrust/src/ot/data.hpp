// Port of harfrust-0.16.1/src/ot/mod.rs, second part: `OtData`.
//
// `OtData` is the shaper's view of a font's OpenType layout tables plus GDEF.
// Upstream it borrows from a per-font cache (`OtCache`) that also memoises
// GDEF glyph props and per-lookup caches. The port has no cache yet: a
// `ShaperFont` here is created per shaping run, so the cache would never be
// reused within a run, and the port builds a fresh `OtData` instead.
//
// That difference is invisible to behaviour: the cache only ever *repeats* a
// pure function of the font bytes.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "font_data.hpp"
#include "ot/layout.hpp"
#include "ot/lookup/coverage.hpp"
#include "ot/mod.hpp"
#include "tables/gdef.hpp"
#include "types.hpp"

namespace harfrust::ot {

using read_fonts::FontData;

/// Port of `lookup_flags`: the `LookupFlag` bits as `u16`.
namespace lookup_flags {
inline constexpr uint16_t RIGHT_TO_LEFT = 0x0001;
inline constexpr uint16_t IGNORE_BASE_GLYPHS = 0x0002;
inline constexpr uint16_t IGNORE_LIGATURES = 0x0004;
inline constexpr uint16_t IGNORE_MARKS = 0x0008;
inline constexpr uint16_t IGNORE_FLAGS = 0x000E;
inline constexpr uint16_t USE_MARK_FILTERING_SET = 0x0010;
inline constexpr uint16_t MARK_ATTACHMENT_TYPE_MASK = 0xFF00;
} // namespace lookup_flags

/// One mark glyph set: the coverage of the glyphs it marks.
///
/// Port of `MarkSet`. Rust adds a page bitmap to settle most queries without
/// touching the coverage; that is a lookup accelerator, not behaviour, so the
/// port goes straight to the coverage.
struct MarkSet {
    /// The set's coverage, already parsed from the GDEF bytes.
    Coverage coverage;
};

/// Port of `OtData`: the font's GSUB/GPOS/GDEF, borrowed.
class OtData {
public:
    /// Port of `OtData::new`: parses whichever tables the font provides.
    ///
    /// GSUB and GPOS are optional (a font may lack either); GDEF is optional
    /// too, and its absence means every glyph is unclassified.
    static OtData new_(const FontData& gsub, const FontData& gpos, const FontData& gdef);

    /// Port of `gsub`: the GSUB header, when the font has one.
    [[nodiscard]] const LayoutTable* gsub() const { return gsub_.has_value() ? &*gsub_ : nullptr; }
    /// Port of `gpos`.
    [[nodiscard]] const LayoutTable* gpos() const { return gpos_.has_value() ? &*gpos_ : nullptr; }

    /// Port of `layout_table`.
    [[nodiscard]] const LayoutTable* layout_table(LayoutTableKind kind) const {
        return kind == LayoutTableKind::Gsub ? gsub() : gpos();
    }

    /// Port of `has_glyph_classes`: a GDEF with a class definition table.
    [[nodiscard]] bool has_glyph_classes() const { return gdef_classes_.has_value(); }

    /// Port of `glyph_class`: the GDEF class of `glyph_id`, 0 when unclassified.
    [[nodiscard]] uint32_t glyph_class(uint32_t glyph_id) const {
        return gdef_classes_.has_value() ? gdef_classes_->get(glyph_id) : 0u;
    }

    /// Port of `glyph_mark_attachment_class`: the mark attachment class, 0 when
    /// the font has no mark class definition table.
    [[nodiscard]] uint32_t glyph_mark_attachment_class(uint32_t glyph_id) const {
        return gdef_mark_classes_.has_value() ? gdef_mark_classes_->get(glyph_id) : 0u;
    }

    /// Port of `glyph_props`: the packing that puts GDEF class into the shaper's
    /// glyph props, with marks carrying their attachment class in the high byte.
    [[nodiscard]] uint16_t glyph_props(uint32_t glyph) const;

    /// Port of `is_mark_glyph`: whether `glyph_id` belongs to mark set
    /// `set_index`.
    [[nodiscard]] bool is_mark_glyph(uint32_t glyph_id, uint16_t set_index) const;

private:
    std::optional<LayoutTable> gsub_;
    std::optional<LayoutTable> gpos_;
    std::optional<ClassDef> gdef_classes_;
    std::optional<ClassDef> gdef_mark_classes_;
    std::vector<MarkSet> mark_sets_;
};

/// Port of `EMPTY_OT_DATA`: what a font with no GSUB, GPOS or GDEF sees.
///
/// Upstream's `LayoutData::ot` is always a value, so every caller dereferences it
/// without a check; the port keeps that shape by pointing at this instance
/// instead of at null.
inline const OtData EMPTY_OT_DATA{};

} // namespace harfrust::ot
