// Port of harfrust-0.16.1/src/ot/shaper/hebrew.rs

#include <array>
#include <cstdint>
#include <optional>

#include "buffer_glyph.hpp"
#include "normalize.hpp"
#include "ot/shaper/mod.hpp"
#include "plan.hpp"
#include "unicode/mod.hpp"

namespace harfrust::ot {

namespace {

/// Port of `reorder_marks_hebrew`: swaps a meteg/below mark before a
/// patach/qamats + sheva/hiriq pair.
void reorder_marks_hebrew_impl(Buffer& buffer, size_t start, size_t end) {
    const auto& infos = buffer.glyph_infos();
    if (start >= infos.size() || end > infos.size() || end < start + 3) return;

    // `marks.windows(3).position(...)`: the first window of three marks that
    // matches. Everything is the *modified* combining class except the last
    // alternative, which is the raw `Below`.
    std::optional<size_t> found;
    for (size_t i = start; i + 2 < end; ++i) {
        const uint8_t c0 = infos[i].modified_combining_class();
        const uint8_t c1 = infos[i + 1].modified_combining_class();
        const uint8_t c2 = infos[i + 2].modified_combining_class();

        // patach or qamats
        const bool first = c0 == unicode::modified_combining_class::CCC17 ||
                           c0 == unicode::modified_combining_class::CCC18;
        // sheva or hiriq
        const bool second = c1 == unicode::modified_combining_class::CCC10 ||
                            c1 == unicode::modified_combining_class::CCC14;
        // meteg or below
        //
        // Both alternatives compare the *modified* class: `CCC22` is meteg and
        // `combining_class::Below` (220) happens to be its own modified class,
        // so this is "modified class is 22 or 220".
        const bool third = c2 == unicode::modified_combining_class::CCC22 ||
                           c2 == unicode::combining_class_codes::Below;
        if (first && second && third) {
            found = i;
            break;
        }
    }

    if (!found.has_value()) return;
    const size_t i = *found + 2;
    buffer.merge_clusters(i - 1, i + 1);
    auto& mutable_infos = buffer.glyph_infos_mut();
    if (i - 1 < mutable_infos.size() && i < mutable_infos.size()) {
        std::swap(mutable_infos[i - 1], mutable_infos[i]);
    }
}

/// Port of `S_DAGESH_FORMS`: the dagesh presentation forms for
/// U+05D0..U+05EA, 0 where the letter has none.
constexpr std::array<uint32_t, 27> S_DAGESH_FORMS = {
    0xFB30,  // ALEF
    0xFB31,  // BET
    0xFB32,  // GIMEL
    0xFB33,  // DALET
    0xFB34,  // HE
    0xFB35,  // VAV
    0xFB36,  // ZAYIN
    0x0000,  // HET
    0xFB38,  // TET
    0xFB39,  // YOD
    0xFB3A,  // FINAL KAF
    0xFB3B,  // KAF
    0xFB3C,  // LAMED
    0x0000,  // FINAL MEM
    0xFB3E,  // MEM
    0x0000,  // FINAL NUN
    0xFB40,  // NUN
    0xFB41,  // SAMEKH
    0x0000,  // AYIN
    0xFB43,  // FINAL PE
    0xFB44,  // PE
    0x0000,  // FINAL TSADI
    0xFB46,  // TSADI
    0xFB47,  // QOF
    0xFB48,  // RESH
    0xFB49,  // SHIN
    0xFB4A,  // TAV
};

} // namespace

/// Port of `reorder_marks_hebrew`, exposed at namespace scope. The definition
/// above is file-local because only `HEBREW_SHAPER` names it, and `shape()`
/// needs the same hook for `normalize()`'s mark reordering, so this forwards.
void reorder_marks_hebrew(Buffer& buffer, size_t start, size_t end) {
    reorder_marks_hebrew_impl(buffer, start, end);
}

/// Port of `compose`.
///
/// The only plan field it reads is `has_gpos_mark`, which
/// `NormalizeContext::plan` carries, so the context is threaded through
/// unchanged and read here.
std::optional<uint32_t> hebrew_compose(const normalize::NormalizeContext& ctx, uint32_t a,
                                       uint32_t b) {
    // Hebrew presentation-form shaping.
    // https://bugzilla.mozilla.org/show_bug.cgi?id=728866
    if (const auto composed = unicode::compose(a, b)) return composed;
    if (ctx.plan->has_gpos_mark) return std::nullopt;

    // Special-case Hebrew presentation forms that are excluded from standard
    // normalization, but wanted for old fonts.
    switch (b) {
        case 0x05B4:  // HIRIQ
            if (a == 0x05D9) return 0xFB1D;  // YOD
            return std::nullopt;
        case 0x05B7:  // PATAH
            if (a == 0x05D9) return 0xFB1F;  // YIDDISH YOD YOD
            if (a == 0x05D0) return 0xFB2E;  // ALEF
            return std::nullopt;
        case 0x05B8:  // QAMATS
            if (a == 0x05D0) return 0xFB2F;  // ALEF
            return std::nullopt;
        case 0x05B9:  // HOLAM
            if (a == 0x05D5) return 0xFB4B;  // VAV
            return std::nullopt;
        case 0x05BC:  // DAGESH
            if (a >= 0x05D0 && a <= 0x05EA) {
                const uint32_t c = S_DAGESH_FORMS[a - 0x05D0];
                if (c != 0) return c;
                return std::nullopt;
            }
            if (a == 0xFB2A) return 0xFB2C;  // SHIN WITH SHIN DOT
            if (a == 0xFB2B) return 0xFB2D;  // SHIN WITH SIN DOT
            return std::nullopt;
        case 0x05BF:  // RAFE
            if (a == 0x05D1) return 0xFB4C;  // BET
            if (a == 0x05DB) return 0xFB4D;  // KAF
            if (a == 0x05E4) return 0xFB4E;  // PE
            return std::nullopt;
        case 0x05C1:  // SHIN DOT
            if (a == 0x05E9) return 0xFB2A;  // SHIN
            if (a == 0xFB49) return 0xFB2C;  // SHIN WITH DAGESH
            return std::nullopt;
        case 0x05C2:  // SIN DOT
            if (a == 0x05E9) return 0xFB2B;  // SHIN
            if (a == 0xFB49) return 0xFB2D;  // SHIN WITH DAGESH
            return std::nullopt;
        default:
            return std::nullopt;
    }
}

/// Port of `HEBREW_SHAPER`.
const OtShaper HEBREW_SHAPER{
    .preprocess_text = nullptr,
    .postprocess_glyphs = nullptr,
    .normalization_preference = NormalizationMode::Auto,
    .compose = hebrew_compose,
    .setup_masks = nullptr,
    .gpos_tag = tag_from_bytes('h', 'e', 'b', 'r'),
    .reorder_marks = reorder_marks_hebrew_impl,
    .zero_width_marks = ZeroWidthMarks::ByGdefLate,
    .fallback_position = true,
};

} // namespace harfrust::ot
