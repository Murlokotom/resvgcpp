// Port of harfrust-0.16.1/src/shaper_font.rs, the part the shapers need.
//
// Upstream `ShaperFont` wraps a `skrifa::Font` plus a scale and a handful of
// caches. The port reaches `read-fonts` directly; the surface here is what the
// shapers call: `nominal_glyph`, `has_glyph`, `glyph_h_advance` and
// `units_per_em`. The advance is in font units, which is what the port's
// `Scale` treats as its input (and what `usvg` asks for).

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "font.hpp"
#include "font_data.hpp"
#include "model/glyph_metrics.hpp"
#include "aat/mod.hpp"
#include "ot/lookup/cache.hpp"
#include "ot/data.hpp"
#include "scale.hpp"
#include "tables/cmap.hpp"
#include "tables/head.hpp"
#include "tables/hhea.hpp"
#include "tables/hmtx.hpp"
#include "tables/maxp.hpp"
#include "tables/os2.hpp"
#include "types.hpp"

namespace harfrust {

/// Port of `LayoutData`: the layout tables and the size of the em.
///
/// Rust also carries `AatData` and `apply_trak`; the port has neither an AAT
/// parser nor a `trak` table reader, and no corpus font has either, so the two
/// are absent rather than stubbed. Every place upstream reads them is a branch
/// that cannot be taken without them.
///
/// C++ deviation: `ot::apply.hpp` declares the same Rust struct under
/// `namespace ot`, where `ApplyContext` lives. They stay two types because
/// `apply.hpp` includes `buffer.hpp`, which cannot include this header; the
/// GSUB/GPOS pass converts at its one entry point.
struct LayoutData {
    const ot::OtData* ot = nullptr;
    /// Port of `LayoutData::aat`: the AAT tables, or the empty set.
    const aat::AatData* aat = nullptr;
    uint16_t units_per_em = 1000;
    /// Port of `LayoutData::apply_trak`: whether the `trak` table applies at the
    /// requested point size. Always false in the port until `trak` is applied.
    bool apply_trak = false;
};

/// Port of `ShaperFont`, restricted to the queries the shapers make.
class ShaperFont {
public:
    /// Port of `ShaperFont::new`. `data` must outlive the font.
    explicit ShaperFont(std::span<const uint8_t> data, uint32_t index = 0);

    /// Whether the font's directory parsed at all.
    ///
    /// Rust's `Font::new` fails outright for an unparsable file; the port keeps
    /// the object but has nothing to read, so callers that need the distinction
    /// (the equivalence probes) ask this.
    [[nodiscard]] bool is_valid() const { return valid_; }

    /// Port of `ShaperFont::new(font)`.
    ///
    /// The interface (`lib.hpp`) passes a `Font`, which owns the bytes; this
    /// constructor is the bridge, and it is the only place the two spellings
    /// meet.
    explicit ShaperFont(const Font& font)
        : ShaperFont(font.data != nullptr
                         ? std::span<const uint8_t>(font.data->data(), font.data->size())
                         : std::span<const uint8_t>(),
                     font.index) {}

    /// Virtual only so a test can supply a synthetic font: the shaper logic
    /// depends on *which* codepoints a face covers, and the corpus has no CJK
    /// face to exercise the branches with. Production subclasses are not
    /// intended and none exist.
    virtual ~ShaperFont() = default;

    /// Port of `nominal_glyph`: the glyph a codepoint maps to, if any.
    ///
    /// For a legacy Windows symbol font this is `map_unicode` in upstream: the
    /// codepoint is first remapped through the Arabic PUA table of the font's
    /// OS/2 symbol page (`0xB200` simplified, `0xB300` traditional) and the
    /// result is looked up in the cmap.
    [[nodiscard]] virtual std::optional<uint32_t> nominal_glyph(uint32_t codepoint) const;

    /// Port of `has_glyph`: whether the font maps the codepoint to a non-zero
    /// glyph.
    ///
    /// Upstream returns `nominal_glyph(codepoint).is_some()`, and its
    /// `nominal_glyph` already treats glyph 0 as "not mapped" for a codepoint
    /// other than U+0000 — which the port's `map_codepoint` reproduces — so the
    /// two agree.
    [[nodiscard]] virtual bool has_glyph(uint32_t codepoint) const {
        return nominal_glyph(codepoint).has_value();
    }

    /// Port of `glyph_h_advance`, in font units.
    [[nodiscard]] virtual int32_t glyph_h_advance(uint32_t glyph) const;

    /// Port of `glyph_v_advance`, in font units and already negated the way
    /// HarfBuzz reports a downward advance.
    [[nodiscard]] virtual int32_t glyph_v_advance(uint32_t glyph) const;

    /// Port of `glyph_extents`, in font units with `height` pointing down.
    [[nodiscard]] virtual std::optional<GlyphExtents> glyph_extents(uint32_t glyph) const;

    /// Port of `glyph_v_origin`'s y half: where the glyph's vertical origin sits
    /// above the baseline, in font units.
    ///
    /// The port has no `VORG` reader, so this is the `glyf` phantom-point path
    /// (with the extents-based fallback), which is what every corpus font uses.
    [[nodiscard]] virtual int32_t glyph_v_origin_y(uint32_t glyph) const;

    /// Port of `units_per_em`.
    [[nodiscard]] virtual uint16_t units_per_em() const { return units_per_em_; }

    /// Port of `OtCache`'s two lookup caches, as the apply pass sees them.
    [[nodiscard]] ot::LookupCache& gsub_lookups() const { return gsub_lookups_; }
    [[nodiscard]] ot::LookupCache& gpos_lookups() const { return gpos_lookups_; }

    /// Port of `ShaperFont::scale`. `Scale::default()` is identity, since
    /// `harfrust` shapes in font units; the accessor exists because the Arabic
    /// stretch pass reads the sign of its x scale.
    [[nodiscard]] const Scale& scale() const { return scale_; }

    /// Port of `layout`: the tables and the em size, borrowed.
    ///
    /// The returned view points at this font, so it must not outlive it.
    [[nodiscard]] LayoutData layout() const {
        return LayoutData{ot_.has_value() ? &*ot_ : &ot::EMPTY_OT_DATA,
                          aat_cache_.has_value() ? &aat_data_ : &aat::EMPTY_AAT_DATA,
                          units_per_em_, apply_trak_};
    }

private:
    std::span<const uint8_t> data_;
    read_fonts::tables::cmap::CmapSubtable cmap_;
    bool has_cmap_ = false;
    /// Set when `FontRef::from_index` succeeded.
    bool valid_ = false;
    read_fonts::tables::hmtx::GlyphMetricRecords h_metrics_;
    /// Port of `ShaperFont::glyph_metrics`: the scaled metrics of one glyph.
    std::optional<read_fonts::model::GlyphMetrics> glyph_metrics_;
    /// Port of `ShaperFont::scale`: `Scale::default()`, which is identity
    /// (`harfrust` shapes in font units).
    Scale scale_;
    /// Port of `ShaperFont::ot`: the font's layout tables.
    std::optional<ot::OtData> ot_;
    /// Port of `symbol_font_page`'s two inputs: whether the charmap is a symbol
    /// one, and the OS/2 table whose `fs_selection` names the page.
    bool symbol_charmap_ = false;
    std::optional<read_fonts::tables::os2::Os2> os2_;
    /// Port of `ShaperFont::aat`: the AAT tables, built when the font has any.
    std::optional<aat::AatCache> aat_cache_;
    /// The view handed out by `layout()`; storage for `aat_cache_`.
    aat::AatData aat_data_;
    /// Port of `ShaperFont::apply_trak`.
    bool apply_trak_ = false;
    /// Port of `OtCache::gsub` / `OtCache::gpos`: the parsed lookups, kept for the
    /// font's lifetime so a run does not re-parse them.
    mutable ot::LookupCache gsub_lookups_;
    mutable ot::LookupCache gpos_lookups_;
    uint16_t units_per_em_ = 1000;

    /// Port of `symbol_font_page`: the OS/2 `fsSelection` high byte, but only
    /// for a version-0 OS/2 and only when the charmap is a symbol one.
    [[nodiscard]] uint16_t symbol_font_page() const;
};

} // namespace harfrust
