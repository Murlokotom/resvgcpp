// Port of harfrust-0.16.1/src/fallback.rs
//
// A font with no GPOS still has to place its marks somehow: each mark is moved
// over its base by comparing the two boxes, with a small table that turns a
// combining class into the direction the mark hangs. The same file also fixes
// up the Unicode spaces the font lacks (an em space becomes an em of advance, a
// figure space a digit's width) and the marks whose class Unicode states in a
// way the script's shaping disagrees with.

#include "fallback.hpp"

#include <cstdio>
#include <cstdlib>

#include <array>
#include <tuple>

#include "buffer_glyph.hpp"
#include "saturating.hpp"
#include "unicode/mod.hpp"

namespace harfrust::fallback {

namespace {

using unicode::GeneralCategory;
namespace ccc = unicode::combining_class_codes;
namespace mcc = unicode::modified_combining_class;

/// Port of `recategorize_combining_class`.
uint8_t recategorize_combining_class(uint32_t u, uint8_t class_) {
    if (class_ >= 200) return class_;

    // Thai / Lao need some per-character work.
    if ((u & ~uint32_t(0xFF)) == 0x0E00) {
        if (class_ == 0) {
            switch (u) {
                case 0x0E31:
                case 0x0E34:
                case 0x0E35:
                case 0x0E36:
                case 0x0E37:
                case 0x0E47:
                case 0x0E4C:
                case 0x0E4D:
                case 0x0E4E:
                    class_ = ccc::AboveRight;
                    break;
                case 0x0EB1:
                case 0x0EB4:
                case 0x0EB5:
                case 0x0EB6:
                case 0x0EB7:
                case 0x0EBB:
                case 0x0ECC:
                case 0x0ECD:
                    class_ = ccc::Above;
                    break;
                case 0x0EBC:
                    class_ = ccc::Below;
                    break;
                default: break;
            }
        } else {
            // Thai virama is below-right.
            if (u == 0x0E3A) class_ = ccc::BelowRight;
        }
    }

    switch (class_) {
        // Hebrew.
        case mcc::CCC10: return ccc::Below;         // sheva
        case mcc::CCC11: return ccc::Below;         // hataf segol
        case mcc::CCC12: return ccc::Below;         // hataf patah
        case mcc::CCC13: return ccc::Below;         // hataf qamats
        case mcc::CCC14: return ccc::Below;         // hiriq
        case mcc::CCC15: return ccc::Below;         // tsere
        case mcc::CCC16: return ccc::Below;         // segol
        case mcc::CCC17: return ccc::Below;         // patah
        case mcc::CCC18: return ccc::Below;         // qamats
        case mcc::CCC20: return ccc::Below;         // qubuts
        case mcc::CCC22: return ccc::Below;         // meteg
        case mcc::CCC23: return ccc::AttachedAbove; // rafe
        case mcc::CCC24: return ccc::AboveRight;    // shin dot
        case mcc::CCC25: return ccc::AboveLeft;     // sin dot
        case mcc::CCC19: return ccc::AboveLeft;     // holam
        case mcc::CCC26: return ccc::Above;         // point varika
        // `mcc::CCC21` (dagesh) keeps its class.
        case mcc::CCC21: return class_;

        // Arabic and Syriac.
        case mcc::CCC27: return ccc::Above;  // fathatan
        case mcc::CCC28: return ccc::Above;  // dammatan
        case mcc::CCC30: return ccc::Above;  // fatha
        case mcc::CCC31: return ccc::Above;  // damma
        case mcc::CCC33: return ccc::Above;  // shadda
        case mcc::CCC34: return ccc::Above;  // sukun
        case mcc::CCC35: return ccc::Above;  // superscript alef
        case mcc::CCC36: return ccc::Above;  // superscript alaph
        case mcc::CCC29: return ccc::Below;  // kasratan
        case mcc::CCC32: return ccc::Below;  // kasra

        // Thai.
        case mcc::CCC103: return ccc::BelowRight;  // sara u / uu
        case mcc::CCC107: return ccc::AboveRight;  // mai

        // Lao.
        case mcc::CCC118: return ccc::Below;  // sign u / uu
        case mcc::CCC122: return ccc::Above;  // mai

        // Tibetan.
        case mcc::CCC129: return ccc::Below;  // sign aa
        case mcc::CCC130: return ccc::Above;  // sign i
        case mcc::CCC132: return ccc::Below;  // sign u

        default: return class_;
    }
}

/// Port of `zero_mark_advances`.
bool zero_mark_advances(Buffer& buffer, size_t start, size_t end,
                        bool adjust_offsets_when_zeroing) {
    auto& infos = buffer.glyph_infos_mut();
    auto& positions = buffer.glyph_positions_mut();
    if (end > infos.size() || end > positions.size() || start > end) return false;
    for (size_t i = start; i < end; ++i) {
        if (infos[i].general_category() == GeneralCategory::NON_SPACING_MARK) {
            GlyphPosition& pos = positions[i];
            if (adjust_offsets_when_zeroing) {
                pos.x_offset = saturating_sub_i32(pos.x_offset, pos.x_advance);
                pos.y_offset = saturating_sub_i32(pos.y_offset, pos.y_advance);
            }
            pos.x_advance = 0;
            pos.y_advance = 0;
        }
    }
    return true;
}

/// Port of `position_mark`.
void position_mark(uint16_t units_per_em, Scale scale, Direction direction,
                   const ShaperFont& font, uint32_t glyph, GlyphPosition& pos,
                   GlyphExtents& base_extents, uint8_t combining_class) {
    const auto mark_extents = font.glyph_extents(glyph);
    if (!mark_extents.has_value()) return;

    const int32_t y_gap = scale.scale_y(int32_t(units_per_em) / 16);
    pos.x_offset = 0;
    pos.y_offset = 0;

    // LEFT and RIGHT marks are not positioned.

    // X positioning.
    switch (combining_class) {
        case ccc::DoubleBelow:
        case ccc::DoubleAbove:
            if (is_horizontal(direction)) {
                pos.x_offset = saturating_sub_i32(
                    saturating_sub_i32(
                        saturating_add_i32(
                            saturating_add_i32(pos.x_offset, base_extents.x_bearing),
                            is_forward(direction) ? base_extents.width : 0),
                        mark_extents->width / 2),
                    mark_extents->x_bearing);
            }
            break;

        case ccc::AttachedBelowLeft:
        case ccc::BelowLeft:
        case ccc::AboveLeft:
            // Left align.
            pos.x_offset = saturating_sub_i32(
                saturating_add_i32(pos.x_offset, base_extents.x_bearing),
                mark_extents->x_bearing);
            break;

        case ccc::AttachedAboveRight:
        case ccc::BelowRight:
        case ccc::AboveRight:
            // Right align.
            pos.x_offset = saturating_sub_i32(
                saturating_sub_i32(
                    saturating_add_i32(
                        saturating_add_i32(pos.x_offset, base_extents.x_bearing),
                        base_extents.width),
                    mark_extents->width),
                mark_extents->x_bearing);
            break;

        default:
            // Center align, which is where AttachedBelow/AttachedAbove/Above/
            // Below and every unrecognised class go.
            pos.x_offset = saturating_sub_i32(
                saturating_add_i32(
                    saturating_add_i32(pos.x_offset, base_extents.x_bearing),
                    (saturating_sub_i32(base_extents.width, mark_extents->width)) / 2),
                mark_extents->x_bearing);
            break;
    }

    const bool is_attached =
        combining_class == ccc::AttachedBelowLeft ||
        combining_class == ccc::AttachedBelow ||
        combining_class == ccc::AttachedAbove ||
        combining_class == ccc::AttachedAboveRight;

    // Y positioning.
    switch (combining_class) {
        case ccc::DoubleBelow:
        case ccc::BelowLeft:
        case ccc::Below:
        case ccc::BelowRight:
        case ccc::AttachedBelowLeft:
        case ccc::AttachedBelow:
            if (!is_attached) {
                // Add a gap.
                base_extents.height = saturating_sub_i32(base_extents.height, y_gap);
            }

            pos.y_offset = saturating_sub_i32(
                saturating_add_i32(base_extents.y_bearing, base_extents.height),
                mark_extents->y_bearing);

            // Never shift up "below" marks.
            if ((y_gap > 0) == (pos.y_offset > 0)) {
                base_extents.height = saturating_sub_i32(base_extents.height, pos.y_offset);
                pos.y_offset = 0;
            }

            base_extents.height = saturating_add_i32(base_extents.height, mark_extents->height);
            break;

        case ccc::DoubleAbove:
        case ccc::AboveLeft:
        case ccc::Above:
        case ccc::AboveRight:
        case ccc::AttachedAbove:
        case ccc::AttachedAboveRight:
            if (!is_attached) {
                // Add a gap.
                base_extents.y_bearing = saturating_add_i32(base_extents.y_bearing, y_gap);
                base_extents.height = saturating_sub_i32(base_extents.height, y_gap);
            }

            pos.y_offset = saturating_sub_i32(
                base_extents.y_bearing,
                saturating_add_i32(mark_extents->y_bearing, mark_extents->height));

            // Don't shift down "above" marks too much.
            if ((y_gap > 0) != (pos.y_offset > 0)) {
                const int32_t correction = -(pos.y_offset / 2);
                base_extents.y_bearing = saturating_add_i32(base_extents.y_bearing, correction);
                base_extents.height = saturating_sub_i32(base_extents.height, correction);
                pos.y_offset = saturating_add_i32(pos.y_offset, correction);
            }

            base_extents.y_bearing =
                saturating_sub_i32(base_extents.y_bearing, mark_extents->height);
            base_extents.height = saturating_add_i32(base_extents.height, mark_extents->height);
            break;

        default: break;
    }
}

/// Port of `FallbackShapeContext`, with the two plan fields the pass reads.
struct FallbackShapeContext {
    uint16_t units_per_em = 1000;
    Scale scale;
    Buffer* buffer = nullptr;
    bool adjust_offsets_when_zeroing = false;
    const ShaperFont* font = nullptr;
    Direction direction = Direction::Invalid;
    std::optional<Script> script;
};

/// Port of `position_around_base`.
bool position_around_base(FallbackShapeContext& ctx, size_t base, size_t end) {
    Direction horizontal_dir = Direction::Invalid;
    const uint16_t units_per_em = ctx.units_per_em;
    ctx.buffer->unsafe_to_break(base, end);

    auto& infos = ctx.buffer->glyph_infos_mut();
    auto& positions = ctx.buffer->glyph_positions_mut();
    if (base >= infos.size() || base >= positions.size() || end > infos.size() ||
        end > positions.size()) {
        return false;
    }

    const GlyphInfo base_info = infos[base];
    const GlyphPosition base_pos = positions[base];
    const uint32_t base_glyph = base_info.glyph_id;

    const auto base_extents_opt = ctx.font->glyph_extents(base_glyph);
    if (!base_extents_opt.has_value()) {
        return zero_mark_advances(*ctx.buffer, base + 1, end, ctx.adjust_offsets_when_zeroing);
    }
    GlyphExtents base_extents = *base_extents_opt;

    base_extents.y_bearing = saturating_add_i32(base_extents.y_bearing, base_pos.y_offset);
    base_extents.x_bearing = base_pos.x_offset;

    // Use the horizontal advance for horizontal positioning: generally a better
    // idea, and it also works for zero-ink glyphs.
    base_extents.width = ctx.font->glyph_h_advance(base_glyph);

    const uint32_t lig_id = base_info.lig_id();
    const int32_t num_lig_components = int32_t(base_info.lig_num_comps());

    int32_t x_offset = 0;
    int32_t y_offset = 0;
    if (is_forward(ctx.direction)) {
        x_offset = saturating_neg_i32(base_pos.x_advance);
        y_offset = saturating_neg_i32(base_pos.y_advance);
    }

    int32_t last_lig_component = -1;
    uint8_t last_combining_class = 255;
    GlyphExtents component_extents = base_extents;
    GlyphExtents cluster_extents = base_extents;
    const Direction direction = ctx.direction;
    const ShaperFont& font = *ctx.font;

    for (size_t i = base + 1; i < end; ++i) {
        GlyphInfo& info = infos[i];
        GlyphPosition& pos = positions[i];
        if (info.modified_combining_class() != 0) {
            if (num_lig_components > 1) {
                const uint32_t this_lig_id = info.lig_id();
                int32_t this_lig_component = int32_t(info.lig_comp()) - 1;

                // Conditions for attaching to the last component.
                if (lig_id == 0 || lig_id != this_lig_id ||
                    this_lig_component >= num_lig_components) {
                    this_lig_component = num_lig_components - 1;
                }

                if (last_lig_component != this_lig_component) {
                    last_lig_component = this_lig_component;
                    last_combining_class = 255;
                    component_extents = base_extents;

                    if (horizontal_dir == Direction::Invalid) {
                        if (is_horizontal(ctx.direction)) {
                            horizontal_dir = ctx.direction;
                        } else if (ctx.script.has_value()) {
                            horizontal_dir =
                                direction_from_script(*ctx.script).value_or(Direction::LeftToRight);
                        } else {
                            horizontal_dir = Direction::LeftToRight;
                        }
                    }

                    const int32_t component =
                        horizontal_dir == Direction::LeftToRight
                            ? this_lig_component
                            : num_lig_components - 1 - this_lig_component;
                    component_extents.x_bearing = clamp_i64_to_i32(
                        int64_t(component_extents.x_bearing) +
                        int64_t(component) * int64_t(component_extents.width) /
                            int64_t(num_lig_components));

                    component_extents.width /= num_lig_components;
                }
            }

            const uint8_t this_combining_class = info.modified_combining_class();
            if (last_combining_class != this_combining_class) {
                last_combining_class = this_combining_class;
                cluster_extents = component_extents;
            }

            position_mark(units_per_em, ctx.scale, direction, font, info.glyph_id, pos,
                          cluster_extents, this_combining_class);

            pos.x_advance = 0;
            pos.y_advance = 0;
            pos.x_offset = saturating_add_i32(pos.x_offset, x_offset);
            pos.y_offset = saturating_add_i32(pos.y_offset, y_offset);
        } else {
            if (is_forward(direction)) {
                x_offset = saturating_sub_i32(x_offset, pos.x_advance);
                y_offset = saturating_sub_i32(y_offset, pos.y_advance);
            } else {
                x_offset = saturating_add_i32(x_offset, pos.x_advance);
                y_offset = saturating_add_i32(y_offset, pos.y_advance);
            }
        }
    }
    return true;
}

/// Port of `position_cluster_impl`.
bool position_cluster_impl(FallbackShapeContext& ctx, size_t start, size_t end) {
    const auto& infos = ctx.buffer->glyph_infos();
    if (end > infos.size()) return false;

    // Find the base glyph.
    size_t i = start;
    while (i < end) {
        if (!infos[i].is_unicode_mark()) {
            // Find the mark glyphs that follow it.
            size_t marks = 0;
            for (size_t j = i + 1; j < end; ++j) {
                const GlyphInfo& info = infos[j];
                if (info.is_hidden() || info.is_default_ignorable() || info.is_unicode_mark()) {
                    ++marks;
                } else {
                    break;
                }
            }
            const size_t j = i + 1 + marks;

            if (!position_around_base(ctx, i, j)) return false;
            i = j - 1;
        }
        i += 1;
    }
    return true;
}

/// Port of `position_cluster`.
bool position_cluster(FallbackShapeContext& ctx, size_t start, size_t end) {
    if (end < start || end - start < 2) return true;
    return position_cluster_impl(ctx, start, end);
}

} // namespace

void recategorize_marks(Buffer& buffer) {
    for (GlyphInfo& info : buffer.glyph_infos_mut()) {
        if (info.general_category() == GeneralCategory::NON_SPACING_MARK) {
            const uint8_t class_ =
                recategorize_combining_class(info.glyph_id, info.modified_combining_class());
            info.set_modified_combining_class(class_);
        }
    }
}

void position_marks(const ShaperFont& font, Buffer& buffer, Direction direction,
                    std::optional<Script> script, bool adjust_offsets_when_zeroing) {
    FallbackShapeContext ctx;
    ctx.units_per_em = font.units_per_em();
    ctx.scale = Scale::default_();
    ctx.buffer = &buffer;
    ctx.adjust_offsets_when_zeroing = adjust_offsets_when_zeroing;
    ctx.font = &font;
    ctx.direction = direction;
    ctx.script = script;

    size_t start = 0;
    const size_t len = buffer.len();
    for (size_t i = 1; i < len; ++i) {
        const GlyphInfo& info = buffer.glyph_infos()[i];
        if (!info.is_unicode_mark() && !info.is_hidden() && !info.is_default_ignorable()) {
            position_cluster(ctx, start, i);
            start = i;
        }
    }

    position_cluster(ctx, start, len);
}

void fallback_kern(Buffer& /*buffer*/) {
    // STUB: this is deprecated in HarfBuzz. Upstream's `fallback_kern` does
    // nothing, so neither does the port; it exists so `shape()` can call the
    // hook at the same place.
}

void fallback_spaces(const ShaperFont& font, Buffer& buffer) {
    namespace t = unicode::space_fallback;

    const Scale scale = Scale::default_();
    const uint16_t units_per_em = font.units_per_em();
    const bool horizontal = is_horizontal(buffer.direction());

    auto& infos = buffer.glyph_infos_mut();
    auto& positions = buffer.glyph_positions_mut();
    const size_t count = std::min(infos.size(), positions.size());
    for (size_t i = 0; i < count; ++i) {
        const GlyphInfo& info = infos[i];
        GlyphPosition& pos = positions[i];
        if (!info.is_unicode_space() || info.ligated()) continue;

        const uint8_t space_type = info.unicode_space_fallback_type();
        switch (space_type) {
            case t::SPACE_EM:
            case t::SPACE_EM_2:
            case t::SPACE_EM_3:
            case t::SPACE_EM_4:
            case t::SPACE_EM_5:
            case t::SPACE_EM_6:
            case t::SPACE_EM_16: {
                const int32_t length =
                    (int32_t(units_per_em) + int32_t(space_type) / 2) / int32_t(space_type);
                if (horizontal) {
                    pos.x_advance = scale.scale_x(length);
                } else {
                    pos.y_advance = saturating_neg_i32(scale.scale_y(length));
                }
                break;
            }

            case t::SPACE_4_EM_18: {
                const int32_t length = int32_t(int64_t(units_per_em) * 4 / 18);
                if (horizontal) {
                    pos.x_advance = scale.scale_x(length);
                } else {
                    pos.y_advance = saturating_neg_i32(scale.scale_y(length));
                }
                break;
            }

            case t::SPACE_FIGURE: {
                for (uint32_t u = uint32_t('0'); u <= uint32_t('9'); ++u) {
                    const auto glyph = font.nominal_glyph(u);
                    if (glyph.has_value()) {
                        if (horizontal) {
                            pos.x_advance = font.glyph_h_advance(*glyph);
                        } else {
                            pos.y_advance = font.glyph_v_advance(*glyph);
                        }
                        break;
                    }
                }
                break;
            }

            case t::SPACE_PUNCTUATION: {
                const auto punct = font.nominal_glyph(uint32_t('.')).has_value()
                                       ? font.nominal_glyph(uint32_t('.'))
                                       : font.nominal_glyph(uint32_t(','));
                if (punct.has_value()) {
                    if (horizontal) {
                        pos.x_advance = font.glyph_h_advance(*punct);
                    } else {
                        pos.y_advance = font.glyph_v_advance(*punct);
                    }
                }
                break;
            }

            case t::SPACE_NARROW:
                // Half-space. A percentage of the space width is as good a
                // guess as the Unicode chart's quarter or fifth of an em.
                if (horizontal) {
                    pos.x_advance /= 2;
                } else {
                    pos.y_advance /= 2;
                }
                break;

            default: break;
        }
    }
}

} // namespace harfrust::fallback
