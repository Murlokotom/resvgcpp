// Port of harfrust-0.16.1/src/ot/mod.rs, second part: `OtData` construction
// and the GDEF-backed glyph properties.

#include "ot/data.hpp"

#include "font_data.hpp"
#include "tables/gdef.hpp"

namespace harfrust::ot {

using read_fonts::FontData;

namespace {

/// Reads the class definition table `header_offset` bytes into GDEF.
std::optional<ClassDef> read_class_def(const read_fonts::tables::gdef::Gdef& gdef,
                                       uint16_t header_offset) {
    if (header_offset == 0) return std::nullopt;
    const auto bytes = gdef.at(header_offset);
    if (!bytes.has_value()) {
        // Rust treats an unreadable offset as an empty class definition, so a
        // broken font classifies every glyph as 0 rather than failing to load.
        return ClassDef{};
    }
    return ClassDef::new_(bytes->bytes());
}

} // namespace

OtData OtData::new_(const FontData& gsub, const FontData& gpos, const FontData& gdef) {
    OtData data;

    if (gsub.len() > 0) {
        LayoutTable table = LayoutTable::new_(gsub.bytes());
        if (table.is_valid()) data.gsub_ = std::move(table);
    }
    if (gpos.len() > 0) {
        LayoutTable table = LayoutTable::new_(gpos.bytes());
        if (table.is_valid()) data.gpos_ = std::move(table);
    }

    const auto gdef_table = read_fonts::tables::gdef::Gdef::read(gdef);
    if (!gdef_table.has_value()) return data;

    // `self.tables.gdef.classes.is_none()` is the upstream test for "no class
    // definition", so a present-but-unreadable table reads as none.
    const auto raw_classes = read_class_def(*gdef_table, gdef_table->glyph_class_def_offset());
    if (raw_classes.has_value() && !raw_classes->is_none()) data.gdef_classes_ = raw_classes;

    const auto raw_mark_classes =
        read_class_def(*gdef_table, gdef_table->mark_attach_class_def_offset());
    if (raw_mark_classes.has_value() && !raw_mark_classes->is_none()) {
        data.gdef_mark_classes_ = raw_mark_classes;
    }

    // Mark glyph sets, version 1.2 and later.
    if (const auto sets_offset = gdef_table->mark_glyph_sets_def_offset();
        sets_offset.has_value() && *sets_offset != 0) {
        if (const auto sets_bytes = gdef_table->at(*sets_offset); sets_bytes.has_value()) {
            if (const auto sets =
                    read_fonts::tables::gdef::MarkGlyphSets::read(*sets_bytes);
                sets.has_value() && sets->format() == 1) {
                const size_t count = sets->mark_glyph_set_count();
                data.mark_sets_.reserve(count);
                for (size_t i = 0; i < count; ++i) {
                    MarkSet set;
                    if (const auto offset = sets->mark_glyph_set_offset(i);
                        offset.has_value() && *offset != 0) {
                        if (const auto coverage_bytes = sets->data().slice(
                                *offset, sets->data().len());
                            coverage_bytes.has_value()) {
                            set.coverage = Coverage::new_(coverage_bytes->bytes());
                        }
                    }
                    data.mark_sets_.push_back(std::move(set));
                }
            }
        }
    }

    return data;
}

uint16_t OtData::glyph_props(uint32_t glyph) const {
    switch (glyph_class(glyph)) {
        case 1: return 0x02;  // GlyphPropsFlags::BASE_GLYPH
        case 2: return 0x04;  // GlyphPropsFlags::LIGATURE
        case 3: {
            const uint32_t cls = glyph_mark_attachment_class(glyph);
            return static_cast<uint16_t>((cls << 8) | 0x08);  // | MARK
        }
        default: return 0;
    }
}

bool OtData::is_mark_glyph(uint32_t glyph_id, uint16_t set_index) const {
    if (set_index >= mark_sets_.size()) return false;
    return mark_sets_[set_index].coverage.covers(glyph_id);
}

} // namespace harfrust::ot
